/* SEARCHER
Explanation:
- Runs searches on its own thread, so that typing never waits for them.
- Only the last query matters: a new one cancels the search that is running.
- While scanning, the search is done again regularly to add what was found in the meantime.
- on_results is called from this thread.
*/

#pragma once

#include "../scanner.hpp"
#include "../search/search.hpp"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class Searcher {
public:
    Searcher(Scanner& _scanner, std::function<void(Search::Results)> _on_results);
    ~Searcher();

    // Returns right away. An empty query stops searching
    void search(const std::string& query);

    // Searches the same query again, after the tree changed
    void update();

    void stop();

private:
    void run();

    Scanner& scanner;
    std::function<void(Search::Results)> on_results;

    std::string query;
    bool pending = false;
    bool stopped = false;
    std::atomic<bool> cancelled{false};

    std::mutex mutex;
    std::condition_variable cv;
    std::thread thread;
};
