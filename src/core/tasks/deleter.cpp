#include "../../../include/core/tasks/deleter.hpp"

#include <chrono>

namespace {

constexpr auto PROGRESS_INTERVAL = std::chrono::milliseconds(100);

bool isInside(const std::string& path, const std::string& folder) {
    return path.compare(0, folder.size(), folder) == 0
        && (path.size() == folder.size() || path[folder.size()] == '/');
}

}

Deleter::Deleter(Scanner& _scanner, std::function<void()> _on_progress, std::function<void(std::string)> _on_error)
    : scanner(_scanner), on_progress(std::move(_on_progress)), on_error(std::move(_on_error)), thread(&Deleter::run, this) {}

Deleter::~Deleter() {
    finish();
}

void Deleter::remove(const fs::path& path) {
    {
        std::lock_guard<std::mutex> lock(mutex);

        for (const auto& queued : queue) {
            if (isInside(path.native(), queued.native())) {
                return;
            }
        }

        queue.push_back(path);
        running = true;
    }
    cv.notify_all();
}

bool Deleter::isRunning() const {
    return running;
}

void Deleter::finish() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        finishing = true;
    }
    cv.notify_all();

    if (thread.joinable()) {
        thread.join();
    }
}

void Deleter::run() {
    std::unique_lock<std::mutex> lock(mutex);

    while (true) {
        cv.wait(lock, [this] { return finishing || !queue.empty(); });
        if (queue.empty()) {
            return;
        }

        const fs::path path = queue.front();
        lock.unlock();

        auto last_progress = std::chrono::steady_clock::now();
        const auto result = scanner.remove(path, [&] {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_progress >= PROGRESS_INTERVAL) {
                last_progress = now;
                on_progress();
            }
        });

        lock.lock();
        queue.pop_front();
        running = !queue.empty();
        lock.unlock();

        if (result.failed) {
            on_error(result.reason);
        }
        on_progress();

        lock.lock();
    }
}
