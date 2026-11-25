#include "../../include/core/snapshot.hpp"

#include <charconv>
#include <fstream>
#include <string_view>
#include <vector>

namespace {

/* First line of the saved sizes
- Older versions saved file lengths, without this line. Comparing them to disk usage would show
  changes that never happened, so these files are ignored until new sizes are saved.
- Can't be mistaken for a directory in these versions: their paths are absolute.
*/
const std::string HEADER = "# bonsai disk usage tree";

// Files with one path per line, saved before the tree. They are still loaded, and replaced the next time sizes are saved
const std::string PATHS_HEADER = "# bonsai disk usage";

// Second line of PATHS_HEADER files, missing from the ones that were saved without the directories of size 0
const std::string PATHS_COMPLETE = "# all folders";

// Names can contain line breaks, which would be read as other directories
std::string escape(std::string_view name) {
    std::string result;
    for (char c : name) {
        if (c == '\n') result += "\\n";
        else if (c == '\\') result += "\\\\";
        else result += c;
    }
    return result;
}

std::string unescape(std::string_view name) {
    std::string result;
    for (size_t i = 0; i < name.size(); i++) {
        if (name[i] == '\\' && i + 1 < name.size()) {
            i++;
            result += name[i] == 'n' ? '\n' : name[i];
        } else {
            result += name[i];
        }
    }
    return result;
}

template <typename T> bool parseNumber(std::string_view text, T& out) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    return error == std::errc() && end == text.data() + text.size();
}

void setSaved(DirTree& tree, uint32_t id, uint64_t size) {
    // Directories that no longer exist are dropped
    if (id == DirTree::NONE) return;

    tree.node(id).snapped.store(size, std::memory_order_relaxed);
    tree.node(id).saved.store(true, std::memory_order_relaxed);
}

void loadTree(std::istream& in, DirTree& tree) {
    // Last directory read at each depth
    struct Parent {
        uint32_t id;
        size_t path_length;
    };

    std::vector<Parent> parents;
    std::string path;
    std::string line;

    while (std::getline(in, line)) {
        const std::string_view text = line;
        const size_t name_start = text.find('\t');
        const size_t size_start = text.rfind('\t'); // Names can contain tabs
        if (name_start == size_start) continue;

        uint32_t depth;
        uint64_t size;
        if (!parseNumber(text.substr(0, name_start), depth) || depth > parents.size()
            || !parseNumber(text.substr(size_start + 1), size)) continue;

        const std::string name = unescape(text.substr(name_start + 1, size_start - name_start - 1));
        uint32_t id = DirTree::NONE;

        parents.resize(depth);
        if (depth == 0) {
            path = name == "/" ? "" : name;
            id = tree.find(name);
        } else {
            const Parent& parent = parents.back();
            path.resize(parent.path_length);
            path += '/';
            path += name;

            // Without a parent in the tree, it can still be the root of the tree: sizes were saved from a directory above it
            id = parent.id != DirTree::NONE ? tree.child(parent.id, name) : tree.find(path);
        }

        setSaved(tree, id, size);
        parents.push_back({id, path.size()});
    }
}

void loadPaths(std::istream& in, DirTree& tree) {
    bool complete = false;
    std::string line;

    while (std::getline(in, line)) {
        if (line == PATHS_COMPLETE) {
            complete = true;
            continue;
        }

        const std::string_view text = line;
        const size_t tab = text.rfind('\t');

        uint64_t size;
        if (tab != std::string_view::npos && parseNumber(text.substr(tab + 1), size))
            setSaved(tree, tree.find(text.substr(0, tab)), size);
    }

    // Directories of size 0 were probably there already, but left out of the file
    if (!complete) {
        tree.forEach([](uint32_t, std::string_view, DirTree::Node& dir) {
            if (dir.size.load(std::memory_order_relaxed) == 0)
                dir.saved.store(true, std::memory_order_relaxed);
        });
    }
}

}

void Snapshot::load(const std::filesystem::path& file, DirTree& tree) {
    std::ifstream in(file);

    std::string header;
    if (!std::getline(in, header)) return;

    if (header == HEADER) {
        loadTree(in, tree);
    } else if (header == PATHS_HEADER) {
        loadPaths(in, tree);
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

    out << HEADER << '\n';

    tree.forEach([&out](uint32_t depth, std::string_view name, const DirTree::Node& dir) {
        // Directories of size 0 too, to know that they aren't new
        out << depth << '\t' << escape(name) << '\t' << dir.size.load(std::memory_order_relaxed) << '\n';
    });

    out.close();
    if (!out) {
        return "Can't write to " + file.string();
    }

    return "";
}
