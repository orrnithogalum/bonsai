#include "../../include/config/editor.hpp"

#include <toml++/toml.hpp>

#include <algorithm>
#include <stdexcept>

namespace {

// Start of a line, lines start at 1. Size of the text if there are less lines
size_t lineOffset(const std::string& text, toml::source_index line) {
    size_t at = 0;
    for (; line > 1; line--) {
        at = text.find('\n', at);
        if (at == std::string::npos) return text.size();
        at++;
    }
    return at;
}

// toml++ counts columns in characters, not in bytes
size_t offset(const std::string& text, const toml::source_position& position) {
    size_t at = lineOffset(text, position.line);
    for (auto column = position.column; column > 1 && at < text.size(); column--) {
        at++;
        while (at < text.size() && (text[at] & 0xC0) == 0x80) at++;
    }
    return at;
}

void replaceValue(std::string& text, const toml::source_region& region, const std::string& value) {
    const size_t start = offset(text, region.begin);
    text.replace(start, offset(text, region.end) - start, value);

    // The other lines move if the value was on many of them, their comments can't stay aligned
    if (region.begin.line != region.end.line) return;
    const size_t old_size = region.end.column - region.begin.column;

    // Keep the comment after the value aligned with the other ones, if there is enough space
    const size_t end = start + value.size();
    const size_t comment = text.find_first_not_of(' ', end);
    if (comment == std::string::npos || text[comment] != '#' || comment - end < 2) return;

    if (value.size() < old_size) {
        text.insert(end, old_size - value.size(), ' ');
    } else {
        text.erase(end, std::min(value.size() - old_size, comment - end - 1));
    }
}

// Whether the section has its own [header], it can also exist only because of its sub-sections
bool hasHeader(const std::string& text, const toml::table& table, const std::string& section) {
    const size_t start = offset(text, table.source().begin);
    std::string header = text.substr(start, offset(text, table.source().end) - start);
    header.erase(std::remove_if(header.begin(), header.end(), [](char c) { return c == ' ' || c == '\t'; }), header.end());
    return header == "[" + section + "]";
}

void addValue(std::string& text, const toml::table* table, const std::string& section, const std::string& line) {
    const std::string newline = text.find("\r\n") == std::string::npos ? "\n" : "\r\n";

    if (!text.empty() && text.back() != '\n') {
        text += newline;
    }

    if (!table || !hasHeader(text, *table, section)) {
        text += newline + "[" + section + "]" + newline + line + newline;
        return;
    }

    // After the last value of the section
    auto last_line = table->source().begin.line;
    for (const auto& [key, node] : *table) {
        if (node.is_table() ? node.as_table()->is_inline() : !node.is_array_of_tables()) {
            last_line = std::max(last_line, node.source().end.line);
        }
    }

    text.insert(lineOffset(text, last_line + 1), line + newline);
}

}

std::string ConfigEditor::set(const std::string& toml, const std::string& section, const std::string& key, const std::string& value) {
    const std::string path = section + "." + key;
    std::string result = toml;

    const toml::table parsed = toml::parse(toml);
    if (const auto node = parsed.at_path(path)) {
        replaceValue(result, node.node()->source(), value);
    } else {
        addValue(result, parsed.at_path(section).as_table(), section, key + " = " + value);
    }

    // Some ways to write a section can't be extended, like an inline table
    try {
        if (toml::parse(result).at_path(path)) return result;
    } catch (const toml::parse_error&) {}

    throw std::runtime_error("Can't add " + path);
}
