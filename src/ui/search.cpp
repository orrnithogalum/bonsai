#include "../../include/ui/search.hpp"

#include "../../include/config/config.hpp"
#include "../../include/ui/menu/columns.hpp"
#include "../../include/utils/format.hpp"

#include <ftxui/screen/color.hpp>
#include <ftxui/screen/string.hpp>

#include <algorithm>
#include <vector>

namespace {

constexpr int PAGE = 10;
constexpr int OTHER_ROWS = 4; // Status, separator, empty line and search bar

const std::string SIZE_LABEL = "Size";
constexpr int MIN_PATH_WIDTH = 6;
constexpr int MIN_NAME_WIDTH = 14; // With its icon, the sizes are hidden if they leave less than this

// Keeps the end of a text, which is the useful part of a path or of what is being typed
std::string truncateStart(const std::string& str, int width) {
    const std::vector<std::string> glyphs = Utf8ToGlyphs(str);
    if (static_cast<int>(glyphs.size()) <= width) {
        return str;
    }
    if (width <= 3) {
        return "";
    }

    size_t start = glyphs.size() - (width - 3);
    // A wide character is followed by an empty glyph, don't keep only half of it
    if (glyphs[start].empty()) {
        start++;
    }

    std::string result = "...";
    for (size_t i = start; i < glyphs.size(); i++) {
        result += glyphs[i];
    }
    return result;
}

// Start of the characters around a position, a character can take many bytes
size_t previousCharacter(const std::string& str, size_t at) {
    while (at > 0 && (str[--at] & 0xC0) == 0x80) {}
    return at;
}

size_t nextCharacter(const std::string& str, size_t at) {
    while (at < str.size() && (str[++at] & 0xC0) == 0x80) {}
    return at;
}

// Matched characters are in another color, or bold on the selected row where colors are hard to read
Element matchedName(const std::string& name, const std::vector<size_t>& positions, int width, bool is_selected) {
    const std::string shown = BonsaiMenuColumns::truncate(name, width);
    const size_t kept = shown == name ? name.size() : shown.size() - std::min<size_t>(shown.size(), 3);

    Elements parts;
    std::string part;
    bool part_matched = false;

    const auto push = [&] {
        if (part.empty()) return;
        auto element = text(part);
        if (part_matched) {
            element |= is_selected ? bold : color(Config::highlightColor());
        }
        parts.push_back(element);
        part.clear();
    };

    for (size_t at = 0; at < shown.size();) {
        size_t end = at + 1;
        while (end < shown.size() && (shown[end] & 0xC0) == 0x80) end++;

        const bool matched = at < kept && std::find(positions.begin(), positions.end(), at) != positions.end();
        if (matched != part_matched) {
            push();
            part_matched = matched;
        }

        part += shown.substr(at, end - at);
        at = end;
    }
    push();

    return hbox(std::move(parts));
}

}

BonsaiSearch::BonsaiSearch(const fs::path& _root, std::function<void(const std::string&)> _on_query, std::function<void(const Search::Result&)> _on_open)
    : root(_root.string()), on_query(std::move(_on_query)), on_open(std::move(_on_open)) {}

void BonsaiSearch::open() {
    opened = true;
    setQuery("", 0);
}

void BonsaiSearch::close() {
    opened = false;
    setQuery("", 0);
}

bool BonsaiSearch::isOpen() const {
    return opened;
}

const std::string& BonsaiSearch::currentQuery() const {
    return query;
}

void BonsaiSearch::setQuery(const std::string& next, size_t next_cursor) {
    query = next;
    cursor = next_cursor;
    open_first = false;

    // Until the new results are there, the previous ones stay displayed: the list would blink at each key press
    if (query.empty()) {
        results = {};
        selected = 0;
    }

    on_query(query);
}

void BonsaiSearch::setResults(Search::Results next) {
    if (!opened || next.query != query) {
        return;
    }

    // Same query searched again: the selection follows its result
    std::string selected_path;
    if (next.query == results.query && selected < static_cast<int>(results.entries.size())) {
        selected_path = results.entries[selected].path;
    }

    results = std::move(next);

    const auto found = std::find_if(results.entries.begin(), results.entries.end(), [&](const Search::Result& result) {
        return selected > 0 && result.path == selected_path;
    });
    selected = found == results.entries.end() ? 0 : static_cast<int>(found - results.entries.begin());

    if (open_first) {
        openSelected();
    }
}

void BonsaiSearch::move(int offset) {
    selected = std::clamp(selected + offset, 0, std::max(0, static_cast<int>(results.entries.size()) - 1));
}

void BonsaiSearch::openSelected() {
    if (results.query != query) {
        open_first = true;
        return;
    }

    open_first = false;
    if (selected < static_cast<int>(results.entries.size())) {
        const Search::Result result = results.entries[selected];
        on_open(result);
    }
}

bool BonsaiSearch::onEvent(const Event& event) {
    if (event == Event::Escape || (event == Event::Backspace && query.empty())) {
        close();
    } else if (event == Event::Return) {
        openSelected();
    } else if (event == Event::ArrowUp) {
        move(-1);
    } else if (event == Event::ArrowDown) {
        move(1);
    } else if (event == Event::PageUp) {
        move(-PAGE);
    } else if (event == Event::PageDown) {
        move(PAGE);
    } else if (event == Event::ArrowLeft) {
        cursor = previousCharacter(query, cursor);
    } else if (event == Event::ArrowRight) {
        cursor = nextCharacter(query, cursor);
    } else if (event == Event::Home) {
        cursor = 0;
    } else if (event == Event::End) {
        cursor = query.size();
    } else if (event == Event::Backspace) {
        if (cursor > 0) {
            const size_t start = previousCharacter(query, cursor);
            setQuery(query.substr(0, start) + query.substr(cursor), start);
        }
    } else if (event == Event::Delete) {
        if (cursor < query.size()) {
            setQuery(query.substr(0, cursor) + query.substr(nextCharacter(query, cursor)), cursor);
        }
    } else if (event == Event::CtrlU) {
        setQuery("", 0);
    } else if (event.is_character()) {
        const std::string character = event.character();
        setQuery(query.substr(0, cursor) + character + query.substr(cursor), cursor + character.size());
    } else {
        return event != Event::Custom;
    }

    return true;
}

Element BonsaiSearch::row(const Search::Result& result, bool is_selected, int width, int size_width) const {
    AppData::BonsaiMenuEntry entry{0, 0, result.name, result.path, result.is_dir};
    entry.is_symlink = result.is_symlink;

    // Same margin as in the explorer
    const std::string icon = " " + BonsaiMenuColumns::iconText(entry, is_selected);
    const int name_width = std::max(0, width - string_width(icon) - size_width);
    const int path_width = name_width - string_width(result.name) - 2;

    // Folder that contains it, from the scanned one
    std::string folder = fs::path(result.path).parent_path().string();
    if (folder.compare(0, root.size(), root) == 0) {
        folder.erase(0, root.size());
    }
    if (!folder.empty() && folder.front() == '/') {
        folder.erase(0, 1);
    }

    auto details = hbox({
        text(path_width >= MIN_PATH_WIDTH ? truncateStart(folder, path_width) : ""),
        hbox({filler(), text(FormatUtils::toReadableShort(result.size))}) | size(WIDTH, EQUAL, size_width)
    });
    auto line = hbox({
        text(icon),
        matchedName(result.name, result.positions, name_width, is_selected),
        filler(),
        is_selected ? details : details | color(Color::GrayDark)
    });

    return is_selected ? line | bgcolor(Color::White) | color(Color::Black)
                       : line | color(Color::White);
}

Element BonsaiSearch::input(int width) const {
    const std::string before = query.substr(0, cursor);
    const std::string after = query.substr(cursor);

    // When there isn't enough room, both sides of the cursor are cut. The last cell is for the cursor at the end
    const int available = std::max(0, width - 1);
    const int before_width = std::min(string_width(before), available - std::min(string_width(after), available / 2));
    const std::string shown_after = BonsaiMenuColumns::truncate(after, available - before_width) + " ";

    // The cursor is displayed before the character that has it
    const size_t next = nextCharacter(shown_after, 0);
    return hbox({
        text(truncateStart(before, before_width)),
        text(shown_after.substr(0, next)) | focusCursorBarBlinking,
        text(shown_after.substr(next))
    });
}

Element BonsaiSearch::render(int width, int height) const {
    width = std::max(0, width);

    const std::string& icon = Config::get().SIDEBAR_SEARCH_ICON;

    Element status;
    if (results.query != query && results.entries.empty() && !query.empty()) {
        status = text("Searching...");
    } else {
        const std::string label = results.count == 1 ? " result" : " results";
        status = hbox({
            text(std::to_string(results.count)) | color(Config::highlightColor()),
            text(label + (results.count == 0 && results.growing ? ", still scanning..." : ""))
        });
    }

    /* Only the results on screen are displayed, around the selected one
    - Not done with a frame: it needs the selected result to have the focus, but it's the search bar that has it to display the cursor
    */
    const int count = static_cast<int>(results.entries.size());
    const int visible = std::max(1, height - OTHER_ROWS);
    const int first = std::clamp(selected - visible / 2, 0, std::max(0, count - visible));

    // Widest size of all the results, so that the column doesn't move while scrolling, and the spacing before it
    int size_width = string_width(SIZE_LABEL);
    for (const auto& result : results.entries) {
        size_width = std::max(size_width, string_width(FormatUtils::toReadableShort(result.size)));
    }
    size_width += 2;

    if (results.entries.empty() || width - size_width < MIN_NAME_WIDTH) {
        size_width = 0;
    }

    Elements rows;
    for (int i = first; i < std::min(first + visible, count); i++) {
        rows.push_back(row(results.entries[i], i == selected, width, size_width));
    }

    // The size is only exact in a hbox, where the filler takes the other cells
    const auto fit = [width](Element element) {
        return hbox({element | size(WIDTH, EQUAL, width), filler()});
    };

    return vbox({
        fit(hbox({status, filler(), text(size_width > 0 ? SIZE_LABEL : "")}) | bold),
        separator(),
        fit(vbox(std::move(rows))) | flex,
        text(""),
        hbox({text(icon) | color(Color::Default), input(std::max(0, width - string_width(icon)))})
    });
}

Element BonsaiSearch::hint() {
    return hbox({text(Config::get().SIDEBAR_SEARCH_ICON) | color(Color::Default), text("Press / to search") | color(Color::GrayDark)});
}
