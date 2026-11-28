/* FUZZY
- Compares a typed word to a name: every character of the word has to be in the name in the same order, not necessarily next to each other
- The score tells how good the match is. It's higher when characters follow each other, or start a part of the name:
    - "bt" → [b]onsai-[t]ui before ro[b]o[t]
- Upper and lower case letters are the same
*/

#pragma once

#include <climits>
#include <string>
#include <string_view>
#include <vector>

class Fuzzy {
public:
    static constexpr int NO_MATCH = INT_MIN;

    // `word` has to be in lower case. If `positions` is given, the index of each matched character is added to it
    static int score(std::string_view word, std::string_view name, std::vector<size_t>* positions = nullptr);

    static std::string toLower(std::string_view text);
};
