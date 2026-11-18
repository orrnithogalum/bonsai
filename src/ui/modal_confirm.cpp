#include "../../include/ui/modal_confirm.hpp"

Component BonsaiModalConfirm::confirm(const std::string& title, const std::string& subtitle, std::function<void ()> action, std::function<void ()> exit) {
    auto component = Container::Horizontal({
        Button("confirm", action, ButtonOption::Ascii()) | bgcolor(Color::Default) | color(Color::SpringGreen2),
        Button("cancel", exit, ButtonOption::Ascii()) | bgcolor(Color::Default) | color(Color::IndianRed),
    });

    component |= Renderer([title, subtitle](Element inner) {
        return vbox({
            text(""),
            text(title) | center,
            text(subtitle) | center,
            text(""),
            inner | center,
            text(""),

        }) | size(WIDTH, GREATER_THAN, 70) | border;
    });
    return component;
}