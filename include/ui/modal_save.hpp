/* MODAL SAVE
- Simple modal component to tell if the sizes were saved, or why they weren't.
- Contains one exit button to close the modal
*/

#pragma once

#include "../core/scanner.hpp"

#include <ftxui/component/component.hpp>

using namespace ftxui;

class BonsaiModalSave {
public:
    // `result` is read on every render, so it must outlive the component
    static Component save(const Scanner::ScannerSnapshotResult& result, std::function<void()> exit);
};
