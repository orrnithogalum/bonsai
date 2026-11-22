/* MENU SORTING
- The orders of the explorer, see AppData::BonsaiMenuSort
*/

#pragma once

#include "../../include/core/app_data.hpp"

#include <string>

class BonsaiMenuSorting {
public:
    // Whether `a` goes before `b`. Files and directories are mixed, except in the default order that is also used for equal entries
    static bool isBefore(const AppData::BonsaiMenuEntry& a, const AppData::BonsaiMenuEntry& b, AppData::BonsaiMenuSort sort);

    // Title of the explorer, with its order if it isn't the default one
    static std::string title(AppData::BonsaiMenuSort sort);
};
