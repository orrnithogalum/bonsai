#include "../../include/core/scanner.hpp"

#include "../../include/config/config.hpp"
#include "../../include/core/walker.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>

void Scanner::loadSnapshot() {
    std::ifstream in(this->db_path);

    auto config = Config::get();
    if (!in.is_open() || !config.ENABLE_FOLDER_SIZE_PERCENTAGES) return;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;

        auto tabPos = line.rfind('\t');
        if (tabPos == std::string::npos) continue;

        std::string path = line.substr(0, tabPos);
        std::string sizeStr = line.substr(tabPos + 1);
        try {
            uint64_t size = std::stoull(sizeStr);

            // Directories that no longer exist are dropped
            uint32_t id = tree.find(path);
            if (id != DirTree::NONE)
                tree.node(id).snapped.store(size, std::memory_order_relaxed);
        } catch (const std::exception&) {
            continue;
        }
    }
}

Scanner::ScannerSnapshotResult Scanner::snapshot() {
    auto config = Config::get();
    if(!config.ENABLE_FOLDER_SIZE_PERCENTAGES) {
        return ScannerSnapshotResult{"ENABLE_FOLDER_SIZE_PERCENTAGES is disabled in the config.", true};
    }

    // Never replace the saved sizes with the ones of an interrupted scan
    if(!this->completed) {
        return ScannerSnapshotResult{"Scanner hasn't completed yet.", true};
    }

    std::error_code ec;
    if (this->db_path.has_parent_path()) {
        fs::create_directories(this->db_path.parent_path(), ec);
    }

    std::ofstream out(this->db_path, std::ios::trunc);
    if (!out.is_open()) {
        return ScannerSnapshotResult{"Can't open " + this->db_path.string(), true};
    }

    tree.forEach([&out](const std::string& path, const DirTree::Node& dir) {
        uint64_t size = dir.size.load(std::memory_order_relaxed);

        // An empty directory reads back as 0 anyway
        if (size != 0) {
            out << path << '\t' << size << '\n';
        }
    });

    out.close();
    if (!out) {
        return ScannerSnapshotResult{"Can't write to " + this->db_path.string(), true};
    }

    // The saved sizes are now the ones to compare to
    tree.forEach([](const std::string&, DirTree::Node& dir) {
        dir.snapped.store(dir.size.load(std::memory_order_relaxed), std::memory_order_relaxed);
    });

    return ScannerSnapshotResult{"", false};
}

uint64_t Scanner::get(const fs::path& path) {
    uint32_t id = tree.find(path.native());

    if (id != DirTree::NONE)
        return tree.node(id).size.load(std::memory_order_relaxed);

    return 0;
}

uint64_t Scanner::getSnapped(const fs::path& path) {
    auto config = Config::get();
    if(!config.ENABLE_FOLDER_SIZE_PERCENTAGES) return 0;

    uint32_t id = tree.find(path.native());

    if (id != DirTree::NONE)
        return tree.node(id).snapped.load(std::memory_order_relaxed);

    return 0;
}

Scanner::ScannerRemoveResult Scanner::remove(const fs::path& path) {
    if (this->running) {
        return ScannerRemoveResult{"Scanner hasn't completed yet.", true};
    }

    uint64_t removed_size = 0;
    uint32_t removed_dir = DirTree::NONE;

    if(fs::is_directory(path)) {
        removed_dir = tree.find(path.native());

        if (removed_dir != DirTree::NONE) {
            removed_size = tree.node(removed_dir).size.load();
        }
    } else {
        // Symlinks aren't counted, and deleting a hard link doesn't free anything as long as there is another one
        struct stat file;
        if (lstat(path.c_str(), &file) == 0 && S_ISREG(file.st_mode) && file.st_nlink == 1) {
            removed_size = static_cast<uint64_t>(file.st_size);
        }
    }

    std::error_code ec;
    try {
        if (fs::is_directory(path)) {
            fs::remove_all(path, ec);
        } else {
            fs::remove(path, ec);
        }
    } catch (const fs::filesystem_error&) {}

    if (ec) {
        return ScannerRemoveResult{ec.message(), true};;
    }

    // Every directory above the removed entry just got smaller
    uint32_t parent = tree.find(path.parent_path().native());

    if (parent != DirTree::NONE) {
        tree.subtract(parent, removed_size);
    }

    if (removed_dir != DirTree::NONE) {
        tree.node(removed_dir).removed = true;
    }

    return ScannerRemoveResult{"", false};;
}

void Scanner::scan() {
    Walker walker(tree, running, std::max(0, Config::get().SCANNER_THREADS));
    walker.run();

    // Stopped before the end
    if (!this->running) return;

    loadSnapshot();
    this->completed = true;
    this->running = false;
}

void Scanner::stop() {
    this->running = false;
}

bool Scanner::isRunning() {
    return this->running;
}
