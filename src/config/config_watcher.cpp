#include "../../include/config/config_watcher.hpp"

#include <chrono>
#include <optional>
#include <sys/stat.h>
#include <tuple>

namespace {

constexpr auto CHECK_INTERVAL = std::chrono::milliseconds(250);

// Changes every time the file is modified or replaced, empty if it doesn't exist
using Version = std::optional<std::tuple<dev_t, ino_t, off_t, time_t, long>>;

Version fileVersion() {
    struct stat st;
    if (stat(Config::path().c_str(), &st) != 0) {
        return std::nullopt;
    }

    return std::make_tuple(st.st_dev, st.st_ino, st.st_size, st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
}

}

ConfigWatcher::ConfigWatcher(std::function<void(Config)> _on_change, std::function<void(std::string)> _on_error)
    : on_change(std::move(_on_change)), on_error(std::move(_on_error)), thread(&ConfigWatcher::run, this) {}

ConfigWatcher::~ConfigWatcher() {
    stop();
}

void ConfigWatcher::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopped = true;
    }
    cv.notify_all();

    if (thread.joinable()) {
        thread.join();
    }
}

void ConfigWatcher::run() {
    Version loaded = fileVersion();
    Version previous = loaded;

    std::unique_lock<std::mutex> lock(mutex);

    while (!cv.wait_for(lock, CHECK_INTERVAL, [this] { return stopped; })) {
        const Version version = fileVersion();

        // Wait for the file to be the same twice in a row, as it could still be being written
        const bool stable = version == previous;
        previous = version;

        // Deleted files are ignored, text editors can do that right before writing the new one
        if (!stable || !version || version == loaded) {
            continue;
        }

        loaded = version;

        try {
            on_change(Config::read());
        } catch (const std::exception& e) {
            on_error(e.what());
        }
    }
}
