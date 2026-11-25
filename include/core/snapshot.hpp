/* SNAPSHOT
Explanation:
- The sizes of the previous run, saved in the cache and compared to the ones of the current scan.
- Only directories are saved. They don't have to be the ones of the same root: what both have in common is used.
*/

#pragma once

#include "dir_tree.hpp"

#include <filesystem>
#include <string>

class Snapshot {
public:
    // Fills the saved sizes of `tree`. Directories that no longer exist are dropped
    static void load(const std::filesystem::path& file, DirTree& tree);

    // Returns an error message, empty if everything went well
    static std::string save(const std::filesystem::path& file, const DirTree& tree);
};
