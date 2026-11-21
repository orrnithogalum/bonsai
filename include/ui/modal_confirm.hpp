/* MODAL CONFIRM
- Simple modal component to confirm an action.
- Contains two buttons (action = confirm & exit = cancel) that will each execute their respective function on click
- The y key confirms, the n and escape keys cancel
*/

#pragma once

#include <ftxui/component/component.hpp>

using namespace ftxui;

class BonsaiModalConfirm {
public:
    static constexpr int CONFIRM_BUTTON = 0;
    static constexpr int CANCEL_BUTTON = 1;

    // `selected` is the index of the focused button, so it must outlive the component
    static Component confirm(const std::string& title, const std::string& subtitle, std::function<void()> action, std::function<void()> exit, int* selected);
};