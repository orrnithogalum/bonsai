#include "../../../include/core/storage/snapshot.hpp"

#include <charconv>
#include <fstream>
#include <string_view>
#include <vector>

namespace {

/* First line of the saved sizes
- Files without it were saved by older versions, in another format and most of them with file lengths instead of
  disk usage. They are ignored until new sizes are saved.
*/
const std::string HEADER = "# bonsai disk usage tree";

// The line isn't read further than the header: it could be any file
bool readHeader(std::istream& in) {
    std::string header(HEADER.size() + 1, '\0');
    return in.read(header.data(), header.size()) && header == HEADER + '\n';
}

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

}

void Snapshot::load(const std::filesystem::path& file, DirTree& tree) {
    std::ifstream in(file);

    if (readHeader(in))
        loadTree(in, tree);
}

std::string Snapshot::save(const std::filesystem::path& file, const DirTree& tree, bool replace_any) {
    std::error_code ec;
    if (!replace_any && std::filesystem::exists(file, ec)) {
        std::ifstream in(file);

        // An empty file has nothing to lose
        if (!std::filesystem::is_regular_file(file, ec) || (std::filesystem::file_size(file, ec) != 0 && !readHeader(in))) {
            return "Not a file of saved sizes, it won't be replaced: " + file.string();
        }
    }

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
