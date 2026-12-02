/* SEARCH
- Takes the place of the explorer while it's open: results, and a search bar below them
- It doesn't search by itself: on_query is called at each key press, and results are given back with setResults()
- Everything is done on the UI thread
*/

#pragma once

#include "../core/search/search.hpp"

#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>

#include <filesystem>
#include <functional>
#include <string>

using namespace ftxui;

namespace fs = std::filesystem;

class BonsaiSearch {
public:
    // `root` is the scanned folder, paths are displayed from there. on_open is called with the chosen result
    BonsaiSearch(const fs::path& root, std::function<void(const std::string&)> on_query, std::function<void(const Search::Result&)> on_open);

    void open();
    void close();
    bool isOpen() const;
    const std::string& currentQuery() const;

    void setResults(Search::Results next);

    // Returns false if the event isn't a key: no key must reach the explorer, which is hidden
    bool onEvent(const Event& event);

    // `width` is the one of the results, the separator takes all the available one
    Element render(int width, int height) const;

    // Displayed below the explorer when the search is closed
    static Element hint();

private:
    void setQuery(const std::string& next, size_t next_cursor);
    void move(int offset);
    void openSelected();
    Element input(int width) const;
    Element row(const Search::Result& result, bool is_selected, int width, int size_width) const;

    std::string root;
    std::function<void(const std::string&)> on_query;
    std::function<void(const Search::Result&)> on_open;

    bool opened = false;
    bool open_first = false; // Enter was pressed before the results of the query
    std::string query;
    size_t cursor = 0; // Position in the query where characters are typed, in bytes
    Search::Results results;
    int selected = 0;
};
