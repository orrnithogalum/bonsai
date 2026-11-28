#include "../../../include/ui/dialogs/error.hpp"

#include <ftxui/component/event.hpp>

Component BonsaiModalError::error(const std::string& title, const std::string& subtitle, std::function<void ()> exit) {
    auto component = Container::Horizontal({
        Button("exit", exit, ButtonOption::Ascii()) | bgcolor(Color::Default),
    });

    component |= Renderer([title, &subtitle](Element inner) {
        return vbox({
            text(""),
            text("  " + title + "  ") | center,
            text("  " + subtitle + "  ") | center | color(Color::IndianRed),
            text(""),
            inner | center,
            text(""),

        }) | size(WIDTH, GREATER_THAN, 70) | border;
    });

    return CatchEvent(component, [exit](Event event) {
        if(event == Event::Escape) {
            exit();
            return true;
        }

        return false;
    });
}
