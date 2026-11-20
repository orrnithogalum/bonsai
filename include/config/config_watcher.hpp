/* CONFIG WATCHER
- Reads the config file again when it changes, from its own thread
- The file is checked regularly instead of using inotify: this also works when it's a symlink (dotfiles),
  and when a text editor replaces the file instead of writing to it
*/

#pragma once

#include "config.hpp"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class ConfigWatcher {
public:
    // Both are called from the thread of the watcher
    ConfigWatcher(std::function<void(Config)> on_change, std::function<void(std::string)> on_error);
    ~ConfigWatcher();

    void stop();

private:
    void run();

    std::function<void(Config)> on_change;
    std::function<void(std::string)> on_error;

    std::mutex mutex;
    std::condition_variable cv;
    bool stopped = false;

    std::thread thread;
};
