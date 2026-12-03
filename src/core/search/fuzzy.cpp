#include "../../../include/core/search/fuzzy.hpp"

#include <algorithm>

namespace {

constexpr int MATCH = 16;          // Each character
constexpr int CONSECUTIVE = 8;     // Each character right after the previous one
constexpr int NAME_START = 14;     // First character of the name
constexpr int PART_START = 10;     // After a separator: bonsai-[t]ui
constexpr int CAMEL_START = 8;     // bonsai[T]ui
constexpr int WHOLE_NAME = 40;
constexpr int GAP = 3;             // Removed for each group of skipped characters, and then one per character
constexpr int MAX_GAP = 15;

// Only ASCII letters have a lower case here, other characters are compared as they are
constexpr char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

constexpr bool isSeparator(char c) {
    const char l = lower(c);
    return static_cast<unsigned char>(c) < 0x80 && !(l >= 'a' && l <= 'z') && !(l >= '0' && l <= '9');
}

int startBonus(std::string_view name, size_t at) {
    if (at == 0) return NAME_START;
    if (isSeparator(name[at - 1]) && !isSeparator(name[at])) return PART_START;
    if (name[at] != lower(name[at]) && name[at - 1] == lower(name[at - 1])) return CAMEL_START;
    return 0;
}

// Best place where the whole word is in the name, npos if there is none
size_t findWhole(std::string_view word, std::string_view name) {
    size_t best = std::string_view::npos;
    int best_bonus = -1;

    for (size_t at = 0; at + word.size() <= name.size(); at++) {
        size_t i = 0;
        while (i < word.size() && lower(name[at + i]) == word[i]) i++;

        if (i == word.size() && startBonus(name, at) > best_bonus) {
            best = at;
            best_bonus = startBonus(name, at);
        }
    }

    return best;
}

}

std::string Fuzzy::toLower(std::string_view text) {
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), lower);
    return result;
}

int Fuzzy::score(std::string_view word, std::string_view name, std::vector<size_t>* positions) {
    if (word.empty()) return 0;

    // Most names stop here: find where the first match of all characters ends
    size_t matched = 0;
    size_t end = 0;
    for (; end < name.size() && matched < word.size(); end++) {
        if (lower(name[end]) == word[matched]) matched++;
    }
    if (matched < word.size()) return NO_MATCH;

    const int length = static_cast<int>(word.size());

    const size_t whole = findWhole(word, name);
    if (whole != std::string_view::npos) {
        if (positions) {
            for (size_t i = 0; i < word.size(); i++) positions->push_back(whole + i);
        }

        return length * MATCH + (length - 1) * CONSECUTIVE + 2 * startBonus(name, whole)
            + (word.size() == name.size() ? WHOLE_NAME : 0);
    }

    // Going back from the end gives the shortest match that ends there
    int score = length * MATCH;
    size_t previous = end;
    const size_t first_position = positions ? positions->size() : 0;

    for (size_t at = end, left = word.size(); left > 0;) {
        at--;
        if (lower(name[at]) != word[left - 1]) continue;

        score += startBonus(name, at);
        if (left < word.size()) {
            const int skipped = static_cast<int>(previous - at - 1);
            score += skipped == 0 ? CONSECUTIVE : -std::min(GAP + skipped, MAX_GAP);
        }

        if (positions) positions->push_back(at);
        previous = at;
        left--;
    }

    if (positions) std::reverse(positions->begin() + first_position, positions->end());
    return score;
}
