#include "../../include/ui/modal_confirm.hpp"

#include <ftxui/component/event.hpp>

Component BonsaiModalConfirm::confirm(std::function<void ()> action, std::function<void ()> exit, int* selected) {
    auto component = Container::Horizontal({
        Button("confirm", action, ButtonOption::Ascii()) | bgcolor(Color::Default) | color(Color::SpringGreen2),
        Button("cancel", exit, ButtonOption::Ascii()) | bgcolor(Color::Default) | color(Color::IndianRed),
    }, selected);

    component |= Renderer([&](Element inner) {
        return vbox({
            text(""),
            text("Are you sure you want to delete the following file / folder?") | center,
            text("This action is irreversible.") | center,
            text(""),
            inner | center,
            text(""),

        }) | size(WIDTH, GREATER_THAN, 70) | border;
    });

    component = CatchEvent(component, [action, exit](Event event) {
        if(event == Event::Character('y') || event == Event::Character('Y')) {
            action();
            return true;
        }

        if(event == Event::Character('n') || event == Event::Character('N')) {
            exit();
            return true;
        }

        return false;
    });

    return component;
}