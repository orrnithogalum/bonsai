/* DELETER
Explanation:
- Deletes files and folders on its own thread, one after the other, so that the UI never waits for the disk.
- Callbacks are called from this thread:
    - on_progress: regularly while something is being deleted, and once after each deletion.
    - on_error: when something couldn't be deleted, with the reason.
*/

#pragma once

#include "../scanner.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class Deleter {
public:
    Deleter(Scanner& _scanner, std::function<void()> _on_progress, std::function<void(std::string)> _on_error);
    ~Deleter();

    // Returns right away. Does nothing if `path` is already being deleted, or is inside a folder that is
    void remove(const fs::path& path);

    bool isRunning() const;

    // Waits until everything is deleted, then stops the thread
    void finish();

private:
    void run();

    Scanner& scanner;
    std::function<void()> on_progress;
    std::function<void(std::string)> on_error;

    // The first path is the one being deleted
    std::deque<fs::path> queue;
    std::atomic<bool> running{false};
    bool finishing = false;

    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
};
