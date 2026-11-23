/* CONFIG WATCHER
- Tells when the config file changes, from its own thread
- The file is checked regularly instead of using inotify: this also works when it's a symlink (dotfiles),
  and when a text editor replaces the file instead of writing to it
*/

#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

class ConfigWatcher {
public:
    // `on_change` is called from the thread of the watcher
    explicit ConfigWatcher(std::function<void()> on_change);
    ~ConfigWatcher();

    void stop();

private:
    void run();

    std::function<void()> on_change;

    std::mutex mutex;
    std::condition_variable cv;
    bool stopped = false;

    std::thread thread;
};
