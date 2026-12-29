#include "../../include/ui/modal_save.hpp"
#include <ftxui/dom/elements.hpp>

Component BonsaiModalSave::save(const Scanner::ScannerSnapshotResult& result, std::function<void ()> exit) {
    auto component = Container::Horizontal({
        Button("exit", exit, ButtonOption::Ascii()) | bgcolor(Color::Default),
    });

    component |= Renderer([&result](Element inner) {
        return vbox({
            text(""),
            text(result.failed ? "Error while saving file and folder sizes." : "File and folder sizes saved.") | center,
            result.failed
                ? text(result.reason) | center | color(Color::IndianRed)
                : emptyElement(),
            text(""),
            inner | center,
            text(""),

        }) | size(WIDTH, GREATER_THAN, 70) | border;
    });
    return component;
}
