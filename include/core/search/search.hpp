/* SEARCH
Explanation:
- Finds files and folders in the scanned tree, without reading the disk: only the best results are checked, to leave out the ones that were deleted.
- What can be typed:
    - bon tui → names that contain each word, in any order (see Fuzzy).
    - src/main → names that match the last part, inside folders that match the other parts. Folders can be skipped between them.
    - /home/user/Doc or ~/Doc → same, so a whole path works too.
    - src/ → everything inside matching folders.
- Every name is compared again for each search, on several threads: names of a folder are next to each other in memory,
  so this is fast enough to be done at each key press.
*/

#pragma once

#include "../storage/dir_tree.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class Search {
public:
    struct Result {
        std::string path;
        std::string name;
        std::vector<size_t> positions; // Characters of the name that were matched
        uint64_t size = 0;             // Space used on the disk, same as in the explorer
        bool is_dir = false;
        bool is_symlink = false;
    };

    struct Results {
        std::string query;
        std::vector<Result> entries; // Best ones first
        size_t count = 0;            // All the matches, there can be more than in `entries`
        bool growing = false;        // Whether the scan is still running, and could find more
    };

    static constexpr size_t MAX_RESULTS = 200;

    /* run(tree, growing, query, cancelled)
    - `growing` tells if the tree is still being scanned, more folders are then expected in the next search.
    - Stops early if `cancelled` returns true, results are then incomplete. It's called from many threads.
    */
    Results run(const std::shared_ptr<DirTree>& tree, bool growing, const std::string& query, const std::function<bool()>& cancelled);

private:
    struct Dir {
        uint32_t id;
        int depth;
    };

    void listDirs(const std::shared_ptr<DirTree>& tree, bool growing);

    // Folders of the last searched tree, only listed again when they may have changed
    std::shared_ptr<DirTree> listed_tree;
    bool complete = false;
    std::vector<Dir> dirs;
};
