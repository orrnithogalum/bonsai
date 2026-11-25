#include "../../include/core/scanner.hpp"

#include "../../include/config/config.hpp"
#include "../../include/core/walker.hpp"
#include "../../include/utils/disk_usage.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

/* Remover
- Deletes files one by one, unlike fs::remove_all(), to update the sizes at the same time.
- Works relative to open directories and never follows symlinks, so nothing outside of the deleted folder can be reached.
- Returns an error message, empty if everything went well. Entries that are already gone aren't errors.
*/
struct Remover {
    DirTree& tree;
    const std::function<void()>& on_progress;

    // `parent` is the node of the directory open as `parent_fd`
    std::string remove(int parent_fd, const std::string& name, const std::string& path, uint32_t parent) {
        struct stat st;
        if (fstatat(parent_fd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0)
            return error(path);

        if (S_ISDIR(st.st_mode))
            return removeDirectory(parent_fd, name, path, parent);

        if (unlinkat(parent_fd, name.c_str(), 0) != 0)
            return error(path);

        // The other types have no size in the scan
        subtract(parent, S_ISREG(st.st_mode) ? DiskUsage::of(st) : 0, 1);

        on_progress();
        return "";
    }

private:
    std::string removeDirectory(int parent_fd, const std::string& name, const std::string& path, uint32_t parent) {
        const int fd = openat(parent_fd, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0)
            return error(path);

        DIR* dir = fdopendir(fd);
        if (!dir) {
            const std::string message = error(path);
            close(fd);
            return message;
        }

        // Listed before deleting anything, as some filesystems skip entries when a directory changes while it's read
        std::vector<std::string> names;
        while (const dirent* entry = readdir(dir)) {
            const std::string entry_name = entry->d_name;
            if (entry_name != "." && entry_name != "..")
                names.push_back(entry_name);
        }

        const uint32_t id = tree.find(path);
        std::string message;

        for (const auto& entry_name : names) {
            message = remove(fd, entry_name, path + "/" + entry_name, id);
            if (!message.empty())
                break;
        }

        closedir(dir);
        if (!message.empty())
            return message;

        if (unlinkat(parent_fd, name.c_str(), AT_REMOVEDIR) != 0)
            return error(path);

        if (id != DirTree::NONE) {
            // What is left is the directory itself, and files that changed since the scan
            subtract(id, tree.node(id).size.load(), tree.node(id).items.load());
            tree.node(id).removed = true;
        }
        subtract(parent, 0, 1);

        on_progress();
        return "";
    }

    // Never more than what was counted in `dir`: it could have changed since the scan, or have been skipped by it
    void subtract(uint32_t dir, uint64_t bytes, uint64_t items) {
        if (dir != DirTree::NONE)
            tree.subtract(dir, std::min(bytes, tree.node(dir).size.load()), std::min(items, tree.node(dir).items.load()));
    }

    static std::string error(const std::string& path) {
        return errno == ENOENT ? "" : std::string(std::strerror(errno)) + ": " + path;
    }
};

/* First line of the saved sizes
- Older versions saved file lengths, without this line. Comparing them to disk usage would show
  changes that never happened, so these files are ignored until new sizes are saved.
- Can't be mistaken for a directory: their paths are absolute.
*/
const std::string SNAPSHOT_HEADER = "# bonsai disk usage";

// Second line, missing from the files that were saved without the directories of size 0
const std::string SNAPSHOT_COMPLETE = "# all folders";

}

std::shared_ptr<DirTree> Scanner::currentTree() const {
    return std::atomic_load(&this->tree);
}

void Scanner::loadSnapshot() {
    std::lock_guard<std::mutex> lock(this->snapshot_mutex);
    loadSnapshot(*currentTree());
}

void Scanner::loadSnapshot(DirTree& into) {
    std::ifstream in(this->db_path);

    auto config = Config::get();
    if (!in.is_open() || !config.ENABLE_FOLDER_SIZE_PERCENTAGES) return;

    std::string line;
    if (!std::getline(in, line) || line != SNAPSHOT_HEADER) return;

    bool complete = false;
    while (std::getline(in, line)) {
        if (line.empty()) continue;

        if (line == SNAPSHOT_COMPLETE) {
            complete = true;
            continue;
        }

        auto tabPos = line.rfind('\t');
        if (tabPos == std::string::npos) continue;

        std::string path = line.substr(0, tabPos);
        std::string sizeStr = line.substr(tabPos + 1);
        try {
            uint64_t size = std::stoull(sizeStr);

            // Directories that no longer exist are dropped
            uint32_t id = into.find(path);
            if (id != DirTree::NONE) {
                into.node(id).snapped.store(size, std::memory_order_relaxed);
                into.node(id).saved.store(true, std::memory_order_relaxed);
            }
        } catch (const std::exception&) {
            continue;
        }
    }

    // Directories of size 0 were probably there already, but left out of the file
    if (!complete) {
        into.forEach([](const std::string&, DirTree::Node& dir) {
            if (dir.size.load(std::memory_order_relaxed) == 0)
                dir.saved.store(true, std::memory_order_relaxed);
        });
    }
}

Scanner::ScannerSnapshotResult Scanner::snapshot() {
    auto config = Config::get();
    if(!config.ENABLE_FOLDER_SIZE_PERCENTAGES) {
        return ScannerSnapshotResult{"app.enable_folder_size_percentages is disabled in the config.", true};
    }

    // Never replace the saved sizes with the ones of an interrupted scan
    if(!this->completed) {
        return ScannerSnapshotResult{"Scanner hasn't completed yet.", true};
    }

    std::lock_guard<std::mutex> lock(this->snapshot_mutex);
    const auto tree = currentTree();

    std::error_code ec;
    if (this->db_path.has_parent_path()) {
        fs::create_directories(this->db_path.parent_path(), ec);
    }

    std::ofstream out(this->db_path, std::ios::trunc);
    if (!out.is_open()) {
        return ScannerSnapshotResult{"Can't open " + this->db_path.string(), true};
    }

    out << SNAPSHOT_HEADER << '\n' << SNAPSHOT_COMPLETE << '\n';

    tree->forEach([&out](const std::string& path, const DirTree::Node& dir) {
        // Directories of size 0 too, to know that they aren't new
        out << path << '\t' << dir.size.load(std::memory_order_relaxed) << '\n';
    });

    out.close();
    if (!out) {
        return ScannerSnapshotResult{"Can't write to " + this->db_path.string(), true};
    }

    // The saved sizes are now the ones to compare to
    tree->forEach([](const std::string&, DirTree::Node& dir) {
        dir.snapped.store(dir.size.load(std::memory_order_relaxed), std::memory_order_relaxed);
        dir.saved.store(true, std::memory_order_relaxed);
    });

    return ScannerSnapshotResult{"", false};
}

uint64_t Scanner::get(const fs::path& path) {
    const auto tree = currentTree();
    uint32_t id = tree->find(path.native());

    if (id != DirTree::NONE)
        return tree->node(id).size.load(std::memory_order_relaxed);

    return 0;
}

uint64_t Scanner::getSnapped(const fs::path& path) {
    auto config = Config::get();
    if(!config.ENABLE_FOLDER_SIZE_PERCENTAGES) return 0;

    const auto tree = currentTree();
    uint32_t id = tree->find(path.native());

    if (id != DirTree::NONE)
        return tree->node(id).snapped.load(std::memory_order_relaxed);

    return 0;
}

bool Scanner::isNew(const fs::path& path) {
    if (this->running || !Config::get().ENABLE_FOLDER_SIZE_PERCENTAGES) return false;

    const auto tree = currentTree();
    uint32_t id = tree->find(path.native());

    if (id == DirTree::NONE || tree->node(id).saved.load(std::memory_order_relaxed))
        return false;

    while ((id = tree->node(id).parent) != DirTree::NONE) {
        if (tree->node(id).saved.load(std::memory_order_relaxed))
            return true;
    }

    return false;
}

int64_t Scanner::getItems(const fs::path& path) {
    const auto tree = currentTree();
    uint32_t id = tree->find(path.native());

    if (id != DirTree::NONE && tree->node(id).listed.load(std::memory_order_relaxed))
        return static_cast<int64_t>(tree->node(id).items.load(std::memory_order_relaxed));

    return -1;
}

Scanner::ScannerRemoveResult Scanner::remove(const fs::path& path, const std::function<void()>& on_progress) {
    if (this->running) {
        return ScannerRemoveResult{"Scanner hasn't completed yet.", true};
    }

    // Not replaced as long as the mutex is held
    std::lock_guard<std::mutex> lock(this->work_mutex);
    const auto tree = currentTree();

    const fs::path parent = path.parent_path();
    const int parent_fd = open(parent.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (parent_fd < 0) {
        return ScannerRemoveResult{std::string(std::strerror(errno)) + ": " + parent.string(), true};
    }

    const std::string error = Remover{*tree, on_progress}.remove(parent_fd, path.filename().string(), path.native(), tree->find(parent.native()));
    close(parent_fd);

    return ScannerRemoveResult{error, !error.empty()};
}

void Scanner::scan() {
    Walker walker(*currentTree(), running, std::max(0, Config::get().SCANNER_THREADS));
    walker.run();

    // Stopped before the end
    if (!this->running) return;

    loadSnapshot();
    this->completed = true;
    this->running = false;
}

bool Scanner::startRefresh() {
    bool expected = false;
    return !this->running && this->refreshing.compare_exchange_strong(expected, true);
}

void Scanner::refresh() {
    std::lock_guard<std::mutex> work_lock(this->work_mutex);

    const auto next = std::make_shared<DirTree>(this->path.string());
    Walker walker(*next, refreshing, std::max(0, Config::get().SCANNER_THREADS));
    walker.run();

    // Stopped before the end: the current sizes are still the ones of a complete scan
    if (!this->refreshing) return;

    {
        std::lock_guard<std::mutex> lock(this->snapshot_mutex);
        loadSnapshot(*next);
        std::atomic_store(&this->tree, next);
    }

    this->refreshing = false;
}

bool Scanner::isRefreshing() {
    return this->refreshing;
}

void Scanner::stop() {
    this->running = false;
    this->refreshing = false;
}

bool Scanner::isRunning() {
    return this->running;
}
