#include "../../../include/core/tasks/searcher.hpp"

#include <chrono>

namespace {

constexpr auto SCAN_INTERVAL = std::chrono::milliseconds(300);

}

Searcher::Searcher(Scanner& _scanner, std::function<void(Search::Results)> _on_results)
    : scanner(_scanner), on_results(std::move(_on_results)), thread(&Searcher::run, this) {}

Searcher::~Searcher() {
    stop();
}

void Searcher::search(const std::string& next) {
    {
        std::lock_guard<std::mutex> lock(mutex);
        query = next;
        pending = true;
        cancelled = true;
    }
    cv.notify_all();
}

void Searcher::update() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        pending = true;
    }
    cv.notify_all();
}

void Searcher::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopped = true;
        cancelled = true;
    }
    cv.notify_all();

    if (thread.joinable()) {
        thread.join();
    }
}

void Searcher::run() {
    Search search;
    bool growing = false;

    std::unique_lock<std::mutex> lock(mutex);

    while (true) {
        const auto ready = [this] { return stopped || pending; };
        if (growing && !query.empty()) {
            cv.wait_for(lock, SCAN_INTERVAL, ready);
        } else {
            cv.wait(lock, ready);
        }

        if (stopped) {
            return;
        }

        pending = false;
        cancelled = false;
        const std::string current = query;
        lock.unlock();

        // Read before the tree: if the scan is done at this point, nothing will be added to the tree
        growing = scanner.isRunning();
        if (!current.empty()) {
            auto results = search.run(scanner.currentTree(), growing, current, [this] { return cancelled.load(); });
            if (!cancelled) {
                on_results(std::move(results));
            }
        }

        lock.lock();
    }
}
