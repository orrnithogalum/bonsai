#include "../../include/core/snapshot.hpp"

#include <fstream>

namespace {

/* First line of the saved sizes
- Older versions saved file lengths, without this line. Comparing them to disk usage would show
  changes that never happened, so these files are ignored until new sizes are saved.
- Can't be mistaken for a directory: their paths are absolute.
*/
const std::string SNAPSHOT_HEADER = "# bonsai disk usage";

// Second line, missing from the files that were saved without the directories of size 0
const std::string SNAPSHOT_COMPLETE = "# all folders";

}

void Snapshot::load(const std::filesystem::path& file, DirTree& tree) {
    std::ifstream in(file);
    if (!in.is_open()) return;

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
            uint32_t id = tree.find(path);
            if (id != DirTree::NONE) {
                tree.node(id).snapped.store(size, std::memory_order_relaxed);
                tree.node(id).saved.store(true, std::memory_order_relaxed);
            }
        } catch (const std::exception&) {
            continue;
        }
    }

    // Directories of size 0 were probably there already, but left out of the file
    if (!complete) {
        tree.forEach([](const std::string&, DirTree::Node& dir) {
            if (dir.size.load(std::memory_order_relaxed) == 0)
                dir.saved.store(true, std::memory_order_relaxed);
        });
    }
}

std::string Snapshot::save(const std::filesystem::path& file, const DirTree& tree) {
    std::error_code ec;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), ec);
    }

    std::ofstream out(file, std::ios::trunc);
    if (!out.is_open()) {
        return "Can't open " + file.string();
    }

    out << SNAPSHOT_HEADER << '\n' << SNAPSHOT_COMPLETE << '\n';

    tree.forEach([&out](const std::string& path, const DirTree::Node& dir) {
        // Directories of size 0 too, to know that they aren't new
        out << path << '\t' << dir.size.load(std::memory_order_relaxed) << '\n';
    });

    out.close();
    if (!out) {
        return "Can't write to " + file.string();
    }

    return "";
}
