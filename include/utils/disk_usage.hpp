/* DISK USAGE
Explanation:
- The space a file really takes on the disk, like du, instead of its length.
- Both can be very different: a sparse file (e.g. a VM image) takes less space than its length,
  and a small file takes at least one whole block on most filesystems.
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <sys/stat.h>

class DiskUsage {
public:
    // st_blocks is always in units of 512 bytes, whatever the block size of the filesystem is
    static uint64_t of(const struct stat& st) {
        return static_cast<uint64_t>(st.st_blocks) * 512;
    }

    /* ofFile(path)
    - Same rules as the scan: only regular files count, symlinks aren't followed and take 0 bytes.
    - Returns nothing if the file can't be read (e.g. it was deleted in the meantime).
    */
    static std::optional<uint64_t> ofFile(const std::filesystem::path& path) {
        struct stat st;
        if (lstat(path.c_str(), &st) != 0)
            return std::nullopt;

        return S_ISREG(st.st_mode) ? of(st) : 0;
    }
};
