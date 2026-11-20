/* SCANNER
Explanation:
- This class scans a filesystem path and computes the total disk usage of directories.
- The scan runs on several threads (see Walker) and stores its results in a tree (see DirTree).
- A directory is never counted twice, even if it can be reached through two paths.
- Sizes can be read while the scan is running: they are atomics, so get() never waits for the scan.
- Virtual filesystems (like /proc, /sys) and network shares (NFS, SMB) are ignored.
- Public interface includes:
    - scan() to start scanning the root path.
    - get(path) to retrieve the total size of a directory (thread-safe).
    - snapshot() to save the sizes to the cache, once the scan has completed.
*/

#pragma once

#include "dir_tree.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>

namespace fs = std::filesystem;

class Scanner {
public:
    /* ScannerRemoveResult
    - Purely used for error messages and error codes
    */
    struct ScannerRemoveResult {
        std::string reason;
        bool failed;
    };

    /* ScannerSnapshotResult
    - Tells if the sizes were saved, and why if they weren't
    */
    struct ScannerSnapshotResult {
        std::string reason;
        bool failed;
    };

    struct SnapshotDiff {
        uint64_t old_size;
        uint64_t new_size;
        double percent_change; // (new-old)/old * 100, 0 if old==0 and new==0
    };

    Scanner(const fs::path& _path, const fs::path& _db_path) : path(_path), db_path(_db_path), tree(_path.string()) {};

    void scan();
    void stop();
    bool isRunning();

    ScannerSnapshotResult snapshot();
    void loadSnapshot();

    /* remove(path, on_progress)
    - Deletes a file or a folder. Sizes are updated after each deleted file, and on_progress is called.
    - Stops at the first error: the sizes are then the ones of what is left.
    - Can take a long time, and must only be called by one thread at a time.
    */
    ScannerRemoveResult remove(const fs::path& path, const std::function<void()>& on_progress);

    uint64_t get(const fs::path& path);
    uint64_t getSnapped(const fs::path& path);

private:
    fs::path path;
    fs::path db_path;

    DirTree tree;

    // Cleared when the scan has completed, or to make it stop early
    std::atomic<bool> running{true};

    // Set only when the whole tree was scanned, sizes are partial otherwise
    std::atomic<bool> completed{false};
};
