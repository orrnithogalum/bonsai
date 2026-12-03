/* SNAPSHOT
Explanation:
- The sizes of the previous run, saved in the cache and compared to the ones of the current scan.
- The file is a tree, with one directory per line, parents before children: depth, name and size, separated by tabs.
  Names are much shorter than paths, and each one is only searched in its parent when loading.
      0    /home/user    5000
      1    Documents     4000
      2    Work          1000
      1    Music         500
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

    /* save(file, tree, replace_any)
    - Returns an error message, empty if everything went well
    - Unless `replace_any` is set, a file that doesn't contain saved sizes is never replaced: the path comes from the config,
      with a mistake it could be any file of the user
    */
    static std::string save(const std::filesystem::path& file, const DirTree& tree, bool replace_any);
};
