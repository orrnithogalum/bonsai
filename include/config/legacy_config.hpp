/* LEGACY CONFIG
- Bonsai used to be configured with bonsai.conf, in its own format (up to version 2.3.1)
- This is only there to convert it to TOML, so that nobody loses their settings when updating
*/

#pragma once

#include <filesystem>
#include <string>

class LegacyConfig {
public:
    // Returns `default_toml` with the settings found in the old config file, invalid ones are left out
    static std::string toToml(const std::filesystem::path& path, std::string default_toml);
};
