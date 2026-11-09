#include "../../include/ui/modal_save.hpp"

Component BonsaiModalSave::save(const Scanner::ScannerSnapshotResult& result, std::function<void ()> exit) {
    auto component = Container::Horizontal({
        Button("exit", exit, ButtonOption::Ascii()) | bgcolor(Color::Default) | color(Color::GrayDark),
    });

    component |= Renderer([&result](Element inner) {
        return vbox({
            text(""),
            text(result.failed ? "Error while saving sizes." : "Sizes saved.") | center,
            result.failed
                ? text(result.reason) | center | color(Color::IndianRed)
                : text("Size changes are now compared to these sizes.") | center,
            text(""),
            inner | center,
            text(""),

        }) | size(WIDTH, GREATER_THAN, 70) | border;
    });
    return component;
}
