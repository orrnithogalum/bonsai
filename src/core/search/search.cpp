#include "../../../include/core/search/search.hpp"

#include "../../../include/core/search/fuzzy.hpp"
#include "../../../include/utils/disk_usage.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <pwd.h>
#include <sys/stat.h>
#include <system_error>
#include <thread>
#include <unistd.h>

namespace {

constexpr unsigned MAX_THREADS = 8;
constexpr size_t DIRS_PER_TASK = 256;

constexpr int SKIPPED_FOLDER = 6; // Removed for each folder between two matched ones
constexpr int MAX_DEPTH = 20;
constexpr int MAX_EXTRA_LENGTH = 40;

struct Query {
    std::vector<std::string> folders;
    std::vector<std::string> words; // Of the name
};

std::vector<std::string> split(const std::string& text, char separator) {
    std::vector<std::string> parts;
    for (size_t start = 0; start <= text.size();) {
        const size_t end = std::min(text.find(separator, start), text.size());
        if (end > start) parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return parts;
}

Query parse(std::string text) {
    if (text == "~" || text.rfind("~/", 0) == 0) {
        const auto* pw = getpwuid(getuid());
        text.replace(0, 1, pw && pw->pw_dir ? pw->pw_dir : "");
    }

    text = Fuzzy::toLower(text);

    Query query;
    const size_t slash = text.rfind('/');
    if (slash != std::string::npos) {
        query.folders = split(text.substr(0, slash), '/');
        text = text.substr(slash + 1);
    }

    query.words = split(text, ' ');
    return query;
}

struct Hit {
    int score;
    uint32_t dir;
    std::string_view name; // Stays valid as long as the tree
    bool is_dir;
};

bool isBetter(const Hit& a, const Hit& b) {
    if (a.score != b.score) return a.score > b.score;
    if (a.is_dir != b.is_dir) return a.is_dir;
    return a.name < b.name;
}

/* How well the folders of the query match a folder and the ones above it
- From the last one to the first one, each one being the closest folder that matches
*/
int scoreFolders(const DirTree& tree, uint32_t dir, const std::vector<std::string>& folders, const std::vector<std::string>& root_folders) {
    int total = 0;
    size_t left = folders.size();

    const auto compare = [&](std::string_view name) {
        const int score = Fuzzy::score(folders[left - 1], name);
        if (score == Fuzzy::NO_MATCH) {
            total -= SKIPPED_FOLDER;
        } else {
            total += score - std::min<int>(name.size() - folders[left - 1].size(), MAX_EXTRA_LENGTH) / 2;
            left--;
        }
    };

    for (uint32_t id = dir; id != DirTree::ROOT && left > 0; id = tree.node(id).parent)
        compare(tree.name(id));

    // Every result is inside of these ones: they only have to match when a whole path is typed
    for (size_t i = root_folders.size(); i-- > 0 && left > 0;) {
        if (root_folders[i].compare(0, folders[left - 1].size(), folders[left - 1]) == 0)
            compare(root_folders[i]);
    }

    return left == 0 ? total : Fuzzy::NO_MATCH;
}

int scoreName(const std::vector<std::string>& words, std::string_view name) {
    int total = 0;
    size_t length = 0;

    for (const auto& word : words) {
        const int score = Fuzzy::score(word, name);
        if (score == Fuzzy::NO_MATCH) return score;

        total += score;
        length += word.size();
    }

    // Shorter names are closer to what was typed
    return total - static_cast<int>(std::min<size_t>(name.size() > length ? name.size() - length : 0, MAX_EXTRA_LENGTH)) / 2;
}

}

void Search::listDirs(const std::shared_ptr<DirTree>& tree, bool growing) {
    if (tree == listed_tree && complete) return;

    listed_tree = tree;
    complete = !growing;

    dirs.assign(1, Dir{DirTree::ROOT, 0});
    for (size_t i = 0; i < dirs.size(); i++) {
        const Dir dir = dirs[i];
        const DirTree::Block* block = tree->node(dir.id).children.load(std::memory_order_acquire);

        for (uint32_t child = 0; block && child < block->count(); child++)
            dirs.push_back(Dir{block->first + child, dir.depth + 1});
    }
}

Search::Results Search::run(const std::shared_ptr<DirTree>& tree, bool growing, const std::string& text, const std::function<bool()>& cancelled) {
    Results results;
    results.query = text;
    results.growing = growing;

    const Query query = parse(text);
    if (query.folders.empty() && query.words.empty()) return results;

    listDirs(tree, growing);
    const std::vector<std::string> root_folders = split(Fuzzy::toLower(tree->name(DirTree::ROOT)), '/');

    std::atomic<size_t> next{0};
    std::mutex mutex;
    std::vector<Hit> best;

    const auto work = [&] {
        // Heap with the worst of the best hits first
        std::vector<Hit> hits;
        size_t count = 0;

        for (size_t start; (start = next.fetch_add(DIRS_PER_TASK)) < dirs.size() && !cancelled();) {
            for (size_t i = start; i < std::min(start + DIRS_PER_TASK, dirs.size()); i++) {
                const Dir dir = dirs[i];
                const DirTree::Node& node = tree->node(dir.id);
                if (node.removed.load(std::memory_order_relaxed)) continue;

                int folders_score = 0;
                if (!query.folders.empty()) {
                    folders_score = scoreFolders(*tree, dir.id, query.folders, root_folders);
                    if (folders_score == Fuzzy::NO_MATCH) continue;
                }

                const auto compare = [&](std::string_view name, bool is_dir) {
                    const int name_score = scoreName(query.words, name);
                    if (name_score == Fuzzy::NO_MATCH) return;
                    count++;

                    const Hit hit{name_score + folders_score - std::min(dir.depth, MAX_DEPTH), dir.id, name, is_dir};
                    if (hits.size() == MAX_RESULTS) {
                        if (!isBetter(hit, hits.front())) return;
                        std::pop_heap(hits.begin(), hits.end(), isBetter);
                        hits.pop_back();
                    }
                    hits.push_back(hit);
                    std::push_heap(hits.begin(), hits.end(), isBetter);
                };

                if (const auto* block = node.children.load(std::memory_order_acquire)) {
                    for (uint32_t child = 0; child < block->count(); child++) {
                        if (!tree->node(block->first + child).removed.load(std::memory_order_relaxed))
                            compare(block->name(child), true);
                    }
                }

                if (const auto* files = node.files.load(std::memory_order_acquire)) {
                    for (const char* name = files->data(); name < files->data() + files->size();) {
                        const std::string_view file(name);
                        compare(file, false);
                        name += file.size() + 1;
                    }
                }
            }
        }

        std::lock_guard<std::mutex> lock(mutex);
        best.insert(best.end(), hits.begin(), hits.end());
        results.count += count;
    };

    // If the system refuses more threads, the ones we got (at least this one) do the whole search
    const size_t tasks = dirs.size() / DIRS_PER_TASK + 1;
    std::vector<std::thread> threads;
    try {
        for (size_t i = 1; i < std::min<size_t>({tasks, MAX_THREADS, std::max(1u, std::thread::hardware_concurrency())}); i++)
            threads.emplace_back(work);
    } catch (const std::system_error&) {}

    work();
    for (auto& thread : threads)
        thread.join();

    std::sort(best.begin(), best.end(), isBetter);

    for (const Hit& hit : best) {
        if (results.entries.size() == MAX_RESULTS || cancelled()) break;

        Result result;
        tree->path(hit.dir, result.path);
        if (result.path != "/") result.path += '/';
        result.path += hit.name;

        // It may have been deleted since the scan
        struct stat st;
        if (lstat(result.path.c_str(), &st) != 0) {
            results.count--;
            continue;
        }

        result.name = hit.name;
        result.is_dir = hit.is_dir;
        result.is_symlink = S_ISLNK(st.st_mode);
        if (hit.is_dir) {
            const uint32_t id = tree->child(hit.dir, hit.name);
            result.size = id == DirTree::NONE ? 0 : tree->node(id).size.load(std::memory_order_relaxed);
        } else if (S_ISREG(st.st_mode)) {
            result.size = DiskUsage::of(st);
        }

        for (const auto& word : query.words)
            Fuzzy::score(word, hit.name, &result.positions);

        results.entries.push_back(std::move(result));
    }

    return results;
}
