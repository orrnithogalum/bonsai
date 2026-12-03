/* SCANNER
Explanation:
- This class scans a filesystem path and computes the total disk usage and number of items of directories.
- The scan runs on several threads (see Walker) and stores its results in a tree (see DirTree).
- A directory is never counted twice, even if it can be reached through two paths.
- Sizes can be read while the scan is running: they are atomics, so get() never waits for the scan.
- Virtual filesystems (like /proc, /sys) and network shares (NFS, SMB) are ignored.
- Public interface includes:
    - scan() to start scanning the root path.
    - get(path) to retrieve the total size of a directory (thread-safe).
    - getItems(path) to retrieve the number of items in a directory and its sub-directories (thread-safe).
    - snapshot() to save the sizes to the cache, once the scan has completed.
    - startRefresh() and refresh() to scan again.
*/

#pragma once

#include "storage/dir_tree.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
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

    explicit Scanner(const fs::path& _path) : path(_path), tree(std::make_shared<DirTree>(_path.string())) {};

    void scan();
    void stop();
    bool isRunning();

    /* Refresh:
    - Scans again from the start, in a new tree that replaces the current one at the end: until then, sizes stay the same.
    - startRefresh() returns false if there is already a scan or a refresh. Else, refresh() has to be called, from any thread.
    - Waits for the current deletion, and deletions wait for it: both change the sizes.
    */
    bool startRefresh();
    void refresh();
    bool isRefreshing();

    ScannerSnapshotResult snapshot();

    // Compare to the sizes in the file of the config, instead of the current ones
    void loadSnapshot();

    // Whether a whole scan was done, snapshot() fails until then
    bool isCompleted() const;

    /* remove(path, on_progress)
    - Deletes a file or a folder. Sizes are updated after each deleted file, and on_progress is called.
    - Stops at the first error: the sizes are then the ones of what is left.
    - Can take a long time, and must only be called by one thread at a time.
    */
    ScannerRemoveResult remove(const fs::path& path, const std::function<void()>& on_progress);

    // Keep the result while using it, a refresh replaces the tree
    std::shared_ptr<DirTree> currentTree() const;

    uint64_t get(const fs::path& path);
    uint64_t getSnapped(const fs::path& path);

    /* isNew(path)
    - Whether a directory was created since the last saved sizes: it isn't in them, but a directory above it is.
    - Always false before the end of the scan, or if the sizes were saved from a directory that doesn't contain it.
    */
    bool isNew(const fs::path& path);

    // -1 if the directory wasn't listed: it's a link, it can't be read, it's skipped by the scan, etc.
    int64_t getItems(const fs::path& path);

private:
    fs::path path;

    // Can be replaced at any time by a refresh: only use it through currentTree()
    std::shared_ptr<DirTree> tree;

    void loadSnapshot(DirTree& into);

    // Held by a refresh or a deletion
    std::mutex work_mutex;

    // Held while using the saved sizes
    std::mutex snapshot_mutex;

    // Cleared when the scan has completed, or to make it stop early
    std::atomic<bool> running{true};

    // Same for a refresh
    std::atomic<bool> refreshing{false};

    // Set only when the whole tree was scanned, sizes are partial otherwise
    std::atomic<bool> completed{false};
};
