/* CONFIG EDITOR
- Changes one setting in the text of a config file, everything else stays as the user wrote it: comments, spaces, order, etc.
*/

#pragma once

#include <string>

class ConfigEditor {
public:
    /* set(toml, section, key, value)
    - Returns `toml` with the new value, written as TOML (strings need their quotes).
    - If the setting is missing, it's added at the end of its section. The section is added too if needed.
    - Throws if `toml` is invalid, or if the setting can't be added.
    */
    static std::string set(const std::string& toml, const std::string& section, const std::string& key, const std::string& value);
};
