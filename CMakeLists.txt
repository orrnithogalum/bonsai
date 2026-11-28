cmake_minimum_required(VERSION 3.14)
project(bonsai VERSION 3.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Can be overridden with -DBONSAI_VERSION, for pre-releases like 1.2.0-rc1
if(NOT DEFINED BONSAI_VERSION)
    set(BONSAI_VERSION ${PROJECT_VERSION})
endif()

include(FetchContent)

FetchContent_Declare(
  ftxui
  GIT_REPOSITORY https://github.com/ArthurSonzogni/ftxui.git
  GIT_TAG v7.0.3
)

FetchContent_Declare(
  tomlplusplus
  GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
  GIT_TAG v3.4.0
)
FetchContent_MakeAvailable(ftxui tomlplusplus)

set(SRC
    src/main.cpp

    src/config/config.cpp
    src/config/editor.cpp
    src/config/watcher.cpp
    src/config/legacy.cpp

    src/core/app_data.cpp
    src/core/scanner.cpp
    src/core/walker.cpp

    src/core/search/fuzzy.cpp
    src/core/search/search.cpp

    src/core/storage/dir_tree.cpp
    src/core/storage/snapshot.cpp

    src/core/tasks/searcher.cpp
    src/core/tasks/deleter.cpp

    src/ui/search.cpp

    src/ui/dialogs/confirm.cpp
    src/ui/dialogs/error.cpp

    src/ui/menu/menu.cpp
    src/ui/menu/columns.cpp
    src/ui/menu/sorting.cpp

    src/ui/views/piechart.cpp
    src/ui/views/treemap.cpp
)

# Embed default config, byte for byte
set(DEFAULT_CONF ${CMAKE_CURRENT_SOURCE_DIR}/res/bonsai.default.toml)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DEFAULT_CONF})

file(READ ${DEFAULT_CONF} DEFAULT_CONF_BYTES HEX)
string(REGEX REPLACE "(..)" "0x\\1," DEFAULT_CONF_BYTES "${DEFAULT_CONF_BYTES}")

file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/gen/defaults.hpp CONTENT
"inline unsigned char bonsai_default[] = {${DEFAULT_CONF_BYTES}};
inline unsigned int bonsai_default_len = sizeof(bonsai_default);
")

include_directories(${CMAKE_CURRENT_BINARY_DIR})

add_executable(bonsai ${SRC})

target_compile_definitions(bonsai PRIVATE
    BONSAI_VERSION="${BONSAI_VERSION}"
)

target_compile_options(bonsai PRIVATE
    $<$<CONFIG:Release>:-O3>
)

target_link_libraries(bonsai
    ftxui::screen
    ftxui::dom
    ftxui::component
    tomlplusplus::tomlplusplus
)
