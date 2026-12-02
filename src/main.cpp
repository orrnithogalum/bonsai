#include "../include/ui/dialogs/confirm.hpp"
#include "../include/ui/dialogs/error.hpp"
#include "../include/config/config.hpp"
#include "../include/config/watcher.hpp"
#include "../include/core/app_data.hpp"
#include "../include/core/tasks/deleter.hpp"
#include "../include/core/scanner.hpp"
#include "../include/core/tasks/searcher.hpp"
#include "../include/ui/search.hpp"
#include "../include/ui/views/piechart.hpp"
#include "../include/ui/views/treemap.hpp"
#include "../include/ui/menu/menu.hpp"
#include "../include/ui/menu/columns.hpp"

#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/terminal.hpp>
#include <filesystem>

#include <atomic>
#include <functional>
#include <iostream>
#include <string>
#include <unistd.h>
#include <thread>
#include <pwd.h>

/* TODO: bug? (can't reproduce anymore...)
-> scanner isn't finished.
-> menu scans for a folder, and updates sizes in list
-> this updates render, that updates piechart.
-> piechart worker doesn't wake up
-> for some reason percentages are updated but folder list isn't?

-> Maybe fixable with callback on scan completed (update render on complete) since this only happens when scanner is done
*/

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
    using namespace ftxui;

    // Print the version and quit, before touching the config or the terminal
    if(argc > 1 && (std::string(argv[1]) == "--version" || std::string(argv[1]) == "-v")) {
        std::cout << "bonsai " << BONSAI_VERSION << std::endl;
        return 0;
    }

    try {
        Config::get();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    auto config = Config::get();
    auto screen = ScreenInteractive::Fullscreen();
    auto default_path = argc == 1 ? fs::current_path() : fs::weakly_canonical(argv[1]);

    if(!fs::exists(default_path)) {
        std::cerr << "Error: Path does not exist: " << default_path << std::endl;
        return 1;
    }

    if(!fs::is_directory(default_path)) {
        std::cerr << "Error: Path isn't a directory: " << default_path << std::endl;
        return 1;
    }

    // Launch scanner
    auto home = fs::path(getpwuid(getuid())->pw_dir);
    auto db_path = fs::weakly_canonical(home / ".cache/bonsai/db.txt");

    Scanner scanner = Scanner(default_path, db_path);
    std::thread scanner_thread([&scanner]() {
        scanner.scan();
    });

    // Init shared menu & pie data
    int selected = 0;
    auto data = std::make_shared<AppData::BonsaiData>();

    data->menu_entries = std::make_shared<std::vector<AppData::BonsaiMenuEntry>>();
    data->menu_labels = std::make_shared<std::vector<std::string>>();

    data->path = std::make_shared<std::string>(default_path);
    data->selected = std::make_shared<int>(0);

    /* Init confirm, error, save, config error & config conversion modals
    - They are closed by their buttons, or with the escape key
    */
    int confirm_selected = BonsaiModalConfirm::CANCEL_BUTTON;
    bool show_confirm_modal = false;
    bool show_error_modal = false;
    int save_selected = BonsaiModalConfirm::CONFIRM_BUTTON;
    bool show_save_modal = false;
    bool show_save_error_modal = false;
    bool show_config_modal = false;
    int convert_selected = BonsaiModalConfirm::CONFIRM_BUTTON;
    bool show_convert_modal = Config::needsConversion();
    bool show_update_error_modal = false;
    std::string config_error;
    std::string update_error;
    Scanner::ScannerRemoveResult result = Scanner::ScannerRemoveResult{"", false};
    Scanner::ScannerSnapshotResult save_result = Scanner::ScannerSnapshotResult{"", false};

    // Only called from the UI thread
    auto apply_config = [&](const Config& next) {
        const bool percentages_enabled = !config.ENABLE_FOLDER_SIZE_PERCENTAGES && next.ENABLE_FOLDER_SIZE_PERCENTAGES;

        config.replace(next);
        show_config_modal = false;

        // The saved sizes aren't loaded while percentages are disabled
        if(percentages_enabled) {
            scanner.loadSnapshot();
        }

        {
            // Wake up both pie and menu on change
            std::lock_guard<std::mutex> lock(data->cv_mutex);
            data->menu_path_changed = true;
            data->pie_path_changed = true;
        }

        data->cv.notify_all();
    };

    // Save a setting changed with a key. If it fails (e.g. read-only config), it's only said once as the setting still works until bonsai is closed
    bool save_failed = false;
    auto save_setting = [&](const std::function<void()>& save) {
        try {
            save();
            save_failed = false;
        } catch (const std::exception& e) {
            if(!save_failed) {
                update_error = e.what();
                show_update_error_modal = true;
            }

            save_failed = true;
        }
    };

    /* Init search:
    - It has its own thread, results are posted to the UI thread
    - Opening a result closes the search, and shows it in the explorer: inside of a folder, or on a file in its folder
    */
    std::function<void(const std::string&)> start_search;

    BonsaiSearch search(default_path,
        [&start_search](const std::string& query) {
            start_search(query);
        },
        [&](const Search::Result& search_result) {
            const fs::path path = search_result.path;

            std::error_code ec;
            if(!fs::exists(fs::symlink_status(path, ec))) {
                // Deleted since the search
                start_search(search.currentQuery());
                return;
            }

            search.close();

            {
                std::lock_guard<std::mutex> lock(data->menu_mutex);
                *data->path = (search_result.is_dir ? path : path.parent_path()).string();
                data->path_to_select = search_result.is_dir ? "" : path.string();
                selected = 0;
                *data->selected = 0;
            }

            {
                // Wake up both pie and menu on change
                std::lock_guard<std::mutex> lock(data->cv_mutex);
                data->menu_path_changed = true;
                data->pie_path_changed = true;
            }

            data->cv.notify_all();
        }
    );

    Searcher searcher(scanner, [&screen, &search](Search::Results results) {
        screen.Post(Closure([&search, results = std::move(results)]() mutable {
            search.setResults(std::move(results));
        }));
        screen.PostEvent(Event::Custom);
    });

    start_search = [&searcher](const std::string& query) {
        searcher.search(query);
    };

    // Show the new sizes, after they changed on another thread
    auto update_views = [data, &screen, &default_path, &searcher] {
        searcher.update();

        // The current folder may have been deleted: go up to the first one that still exists
        screen.Post(Closure([data, &default_path] {
            std::lock_guard<std::mutex> lock(data->menu_mutex);
            std::error_code ec;
            fs::path path = *data->path;

            while(path != default_path && path.has_relative_path() && !fs::exists(path, ec)) {
                path = path.parent_path();
            }

            if(path == *data->path) {
                return;
            }

            *data->path = path.string();

            std::lock_guard<std::mutex> cv_lock(data->cv_mutex);
            data->menu_path_changed = true;
            data->pie_path_changed = true;
            data->cv.notify_all();
        }));

        {
            // Wake up both pie and menu on change
            std::lock_guard<std::mutex> lock(data->cv_mutex);
            data->menu_path_changed = true;
            data->pie_path_changed = true;
        }

        data->cv.notify_all();
    };

    /* Deletion:
    - Runs on its own thread, the explorer and the pie chart are updated while it's in progress
    - Anything that isn't a wake up is posted to the UI thread
    */
    std::atomic<bool> ui_closed{false};

    Deleter deleter(scanner,
        update_views,
        [&](std::string reason) {
            if(ui_closed) {
                std::cerr << "Error: " << reason << std::endl;
                return;
            }

            screen.Post(Closure([&, reason = std::move(reason)] {
                result = Scanner::ScannerRemoveResult{reason, true};
                show_error_modal = true;
            }));
            screen.PostEvent(Event::Custom);
        }
    );

    // Path of the highlighted entry, empty in an empty folder or on ".."
    auto selected_entry = [data, &selected]() -> fs::path {
        std::lock_guard<std::mutex> lock(data->menu_mutex);

        if(selected >= 0 && selected < (int)data->menu_entries->size()) {
            return (*data->menu_entries)[selected].path;
        }

        return {};
    };

    // Set when the modal opens: the entries can move before the answer
    fs::path delete_path;

    auto confirm_modal = BonsaiModalConfirm::confirm(
        "Are you sure you want to delete the following file / folder?", "This action is irreversible.",
        [&deleter, &delete_path, &show_confirm_modal] {
            show_confirm_modal = false;
            deleter.remove(delete_path);
        },
        [&]{
            show_confirm_modal = false;
        },
        &confirm_selected
    );

    auto error_modal = BonsaiModalError::error("Error during file / folder removal.", result.reason,
        [&show_error_modal](){
            show_error_modal = false;
        }
    );

    // Save the current sizes, whatever app.update_sizes_on_close is
    auto save_sizes = [data, &scanner, &save_result, &show_save_error_modal] {
        save_result = scanner.snapshot();

        if(save_result.failed) {
            show_save_error_modal = true;
            return;
        }

        {
            // Wake up menu to refresh the percentages
            std::lock_guard<std::mutex> lock(data->cv_mutex);
            data->menu_path_changed = true;
        }

        data->cv.notify_all();
    };

    auto save_modal = BonsaiModalConfirm::confirm(
        "Save the current file and folder sizes?", "Size changes will then be compared to these sizes.",
        [save_sizes, &show_save_modal] {
            show_save_modal = false;
            save_sizes();
        },
        [&show_save_modal] {
            show_save_modal = false;
        },
        &save_selected
    );

    auto save_error_modal = BonsaiModalError::error("Error while saving file and folder sizes.", save_result.reason,
        [&show_save_error_modal] {
            show_save_error_modal = false;
        }
    );

    auto config_modal = BonsaiModalError::error("The new config is invalid, the previous one is still used.", config_error,
        [&show_config_modal](){
            show_config_modal = false;
        }
    );

    /* Config conversion:
    - Asked on the first launch after an update from a version that used bonsai.conf
    - Cancelling creates the default config, so it's only asked once
    - Quitting without an answer doesn't create anything, so it's asked again on the next launch
    */
    auto cancel_convert = [&] {
        show_convert_modal = false;

        try {
            Config::createDefault();
        } catch (const std::exception& e) {
            update_error = e.what();
            show_update_error_modal = true;
        }
    };

    auto convert_modal = BonsaiModalConfirm::confirm(
        "Bonsai is now configured with bonsai.toml. Convert your old bonsai.conf?",
        "It will be renamed to bonsai.conf.old. Cancel to use the default config.",
        [&] {
            show_convert_modal = false;

            try {
                Config::convertOld();
                apply_config(Config::read());
                Config::archiveOld();
            } catch (const std::exception& e) {
                update_error = e.what();
                show_update_error_modal = true;
            }
        },
        cancel_convert,
        &convert_selected
    );

    auto update_error_modal = BonsaiModalError::error("Error while updating the config.", update_error,
        [&show_update_error_modal](){
            show_update_error_modal = false;
        }
    );

    /* Init menu:
    - Use a container to keep focus through the entire render.
      If a menu component is embeded in a slew of elements, it becomes static
    - Allow going back in tree with escape or backspace keys
    */
    MenuOption option;

    auto menu_component = BonsaiMenu::menu(&screen, data, &selected, &config.SIDEBAR_WIDTH, default_path, option);
    menu_component = CatchEvent(menu_component, [data, &deleter, &default_path, &delete_path, &confirm_selected, &show_confirm_modal, selected_entry](Event event) {
        // Shift + delete, ftxui has no name for it
        if (event == Event::Special("\x1B[3;2~")) {
            const fs::path path = selected_entry();
            if(!path.empty()) {
                deleter.remove(path);
            }

            return true;
        }

        if (event == Event::Delete) {
            delete_path = selected_entry();

            if(!delete_path.empty()) {
                // Always reopen on cancel, whatever was selected last time
                confirm_selected = BonsaiModalConfirm::CANCEL_BUTTON;
                show_confirm_modal = true;
            }

            return true;
        }

        if(event == Event::Backspace || event == Event::Escape) {
            std::string new_path;
            {
                std::lock_guard<std::mutex> lock(data->menu_mutex);

                std::error_code ec; // The current folder may not exist anymore
                if(fs::equivalent(*data->path, default_path, ec)) {
                    return true;
                }

                std::filesystem::path p(*data->path);
                new_path = p.parent_path().string();

                *data->path = new_path;
            }

            {
                // Wake up both pie and menu on change
                std::lock_guard<std::mutex> lock(data->cv_mutex);
                data->menu_path_changed = true;
                data->pie_path_changed = true;
            }

            data->cv.notify_all();
            return true;
        }

        return false;
    });

    auto menu_container = Container::Vertical({menu_component});
    std::thread menu_thread(BonsaiMenu::worker, &screen, data, &selected, &scanner, default_path);


    /* Init pie:
    - No need for a containter this time, as the component isn't interactive
    */
    data->pie_entries = std::make_shared<std::vector<AppData::BonsaiPieEntry>>();

    auto pie_component = BonsaiPie::pie(data, &scanner, &deleter, default_path);
    std::thread pie_thread(BonsaiPie::worker, &screen, data, &scanner, default_path);

    // Both views of the chart use the data of the pie worker, only the selected one is rendered
    bool show_treemap = false;
    auto treemap_component = BonsaiTreemap::treemap(data, &scanner, &deleter);

    auto chart_component = Renderer([&] {
        return show_treemap ? treemap_component->Render() : pie_component->Render();
    });

    auto search_view = [&](int width) {
        return vbox({
            text(" "),
            text("Search") | center | bold,
            text(" "),
            text(" "),
            search.render(width, Terminal::Size().dimy - 4) | flex
        });
    };

    auto left = Renderer(menu_container, [&] {
        if(search.isOpen()) {
            // One cell is left empty before the separator, like in the explorer
            return search_view(config.SIDEBAR_WIDTH - 1);
        }

        std::lock_guard<std::mutex> lock_m(data->menu_mutex);

        return vbox({
            text(" "),
            text("Explorer") | center | bold,
            text(" "),
            text(" "),
            menu_component->Render() | flex,
            BonsaiSearch::hint()
        });
    });

    auto split = ResizableSplitLeft(left, chart_component, &config.SIDEBAR_WIDTH);

    // The search takes the place of the chart too, unless it's disabled in the config
    auto fullscreen_search = [&] {
        return search.isOpen() && config.SEARCH_FULLSCREEN;
    };

    auto window = Renderer(split, [&, split] {
        return fullscreen_search() ? search_view(Terminal::Size().dimx) : split->Render();
    });

    window |= Modal(confirm_modal, &show_confirm_modal);
    window |= Modal(error_modal, &show_error_modal);
    window |= Modal(save_modal, &show_save_modal);
    window |= Modal(save_error_modal, &show_save_error_modal);
    window |= Modal(config_modal, &show_config_modal);
    window |= Modal(convert_modal, &show_convert_modal);
    window |= Modal(update_error_modal, &show_update_error_modal);

    // Let the app handle Ctrl+C, so that it closes the same way as with q
    screen.ForceHandleCtrlC(false);

    // Quit with q, allow sidebar resize with arrow keys
    auto app = CatchEvent(window, [&](Event event) {
        const bool modal_open = show_confirm_modal || show_error_modal || show_save_modal || show_save_error_modal || show_config_modal
            || show_convert_modal || show_update_error_modal;

        // While searching, every character is typed in the search bar
        if(search.isOpen() && !modal_open && event != Event::CtrlC) {
            if(event.is_mouse()) {
                // The explorer is still there, but hidden
                if(fullscreen_search() || event.mouse().x < config.SIDEBAR_WIDTH) return true;
            } else if(search.onEvent(event)) {
                return true;
            } else if(fullscreen_search() && (event == Event::ArrowLeft || event == Event::ArrowRight)) {
                // No sidebar to resize
                return true;
            }
        }

        if(event == Event::Character('/') && !search.isOpen() && !modal_open) {
            search.open();
            return true;
        }

        if (event == Event::Character('q') || event == Event::Character('Q') || event == Event::CtrlC) {
            screen.Exit();
            return true;
        }

        // Ask to save sizes
        if(event == Event::Character('s') && !modal_open) {
            save_selected = BonsaiModalConfirm::CONFIRM_BUTTON;
            show_save_modal = true;
            return true;
        }

        // Shift + s, save sizes without asking
        if(event == Event::Character('S') && !modal_open) {
            save_sizes();
            return true;
        }

        // Scan again from the starting folder, unless a scan is already running
        if((event == Event::Character('r') || event == Event::Character('R')) && !modal_open) {
            if(scanner.startRefresh()) {
                // The previous scan is over
                scanner_thread.join();
                scanner_thread = std::thread([&scanner, update_views] {
                    scanner.refresh();
                    update_views();
                });
            }

            return true;
        }

        // Show or hide a column of the explorer
        if(event.is_character() && event.character().size() == 1 && !modal_open) {
            if(const auto setting = BonsaiMenuColumns::columnSetting(event.character()[0] - '1')) {
                config.*setting = !(config.*setting);
                config.publish();
                save_setting([&] { config.saveColumn(setting); });

                {
                    std::lock_guard<std::mutex> lock(data->cv_mutex);
                    data->menu_path_changed = true;
                }

                data->cv.notify_all();
                return true;
            }
        }

        // Switch to the next order of the explorer
        if((event == Event::Character('o') || event == Event::Character('O')) && !modal_open) {
            config.SIDEBAR_SORT = static_cast<AppData::BonsaiMenuSort>((config.SIDEBAR_SORT + 1) % AppData::SORT_COUNT);
            config.publish();
            save_setting([&] { config.saveSort(); });

            {
                std::lock_guard<std::mutex> lock(data->cv_mutex);
                data->menu_path_changed = true;
            }

            data->cv.notify_all();
            return true;
        }

        // Switch between rings and treemap
        if((event == Event::Character('t') || event == Event::Character('T')) && !modal_open) {
            show_treemap = !show_treemap;
            return true;
        }

        if(event == Event::ArrowRight && !modal_open) {
            config.SIDEBAR_WIDTH += 1;
            return true;
        }

        if(event == Event::ArrowLeft && !modal_open) {
            config.SIDEBAR_WIDTH -= 1;
            return true;
        }

        return false;
    });

    /* Reload the config when its file changes
    - The watcher has its own thread, so everything is done in tasks posted to the UI thread
    - This includes reading the file: the UI thread also writes to it, an older version must never be applied
    */
    ConfigWatcher config_watcher([&] {
        screen.Post(Closure([&] {
            try {
                apply_config(Config::read());
            } catch (const std::exception& e) {
                config_error = e.what();
                show_config_modal = true;
            }
        }));
        screen.PostEvent(Event::Custom);
    });

    // Render UI
    screen.Loop(app);


    // Stop app
    config_watcher.stop();
    searcher.stop();
    ui_closed = true;
    if(deleter.isRunning()) {
        std::cout << "Finishing the deletion, press Ctrl+C to stop it..." << std::endl;
    }

    scanner.stop();
    AppData::stop(data);

    // Save sidebar width
    try {
        config.saveSidebarWidth();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }

    scanner_thread.join();
    menu_thread.join();
    pie_thread.join();
    deleter.finish();

    // Save sizes for the next run, unless the old config is still there: it could have disabled this
    if(config.UPDATE_SIZES_ON_CLOSE && !Config::needsConversion()) {
        scanner.snapshot();
    }

    return 0;
}
