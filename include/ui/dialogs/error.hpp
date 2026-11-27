/* MODAL ERROR
- Simple modal component to display error information.
- Contains one exit button to close the modal, the escape key does the same
*/

#pragma once

#include <ftxui/component/component.hpp>

using namespace ftxui;

class BonsaiModalError {
public:
    // `subtitle` is read on every render, so it must outlive the component
    static Component error(const std::string& title, const std::string& subtitle, std::function<void()> exit);
};