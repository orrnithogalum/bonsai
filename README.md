# Bonsai

Bonsai is a terminal user interface (TUI) remake of the GNOME Baobab disk usage analyzer.  
It provides a lightweight, fast, and visually structured way to explore disk usage on Linux systems directly in the terminal.

<p align="center">
  <img src="img/app.gif" alt="App preview" width="640">
</p>

## Features

- Navigable sidebar displaying folder sizes, sorted by a scanning algorithm
- Responsive UI
- Pie chart visualization similar to GNOME Baobab:
  - Multiple rings representing nested directories
  - Color-coded sections for files and folders
  - Labels for each item
- Built using **CMake** and **FTXUI** for a modern TUI experience
- Multi-threaded scan, with folder sizes kept in a tree for efficient lookups
- Dynamic pie chart updates when navigating between folders in the sidebar  
- Pie chart highlighting when hovering over folders or files 
- Asynchronous UI rendering
- User customization via configuration file
- Ability to remove files / folders

> [!TIP]
> You can check the scan progress in the top-right corner of your terminal.
> - If a status message is visible → the scanner is still running.
> - If nothing is displayed → the scan has completed.
> - The full pie chart is only displayed when the scanner has completed.

## Planned Features

- Ability to search for folders
- Translations?
- Windows port?

## Dependencies
Before compiling, make sure you have:

- rgb compliant terminal
- cmake and a c compiler
- xxd (usually installed if you have vim)

## Usage

```bash
bonsai             # scan the current directory
bonsai <path>      # scan another directory
bonsai --version   # print the version
```

### Keyboard Controls

- `Q / CTRL+C` → quit
- `BACKSPACE / ESCAPE` → go up a folder
- `RETURN` → go down a folder
- `UP / DOWN` arrows → navigate menu
- `RIGHT / LEFT` arrows → resize sidebar
- `ESCAPE` → if prompted: exit a modal
- `RETURN` → if prompted: select button in a modal
- `RIGHT / LEFT` arrows → if prompted: navigate modal buttons
- `SUPPR` → delete the selected file / folder
- `S` → save the current sizes, the size changes are then compared to them (once the scan has completed)

### Mouse Controls
> [!WARNING]
> This app is designed to be keyboard-only, but ftxui does provide some mouse controls

- `SCROLL` → navigate menu
- `LEFT CLICK` → if promted: select button in a modal

## Configuration

The configuration file is created on first launch at `~/.config/bonsai/bonsai.conf`.

Bonsai shows how much each folder grew or shrank compared to the sizes saved in its cache:
- `ENABLE_FOLDER_SIZE_PERCENTAGES` → show the size changes
- `UPDATE_SIZES_ON_CLOSE` → save the new sizes when closing the app. Set it to `false` to keep comparing to the last saved sizes, and press `S` to save new ones (nothing is shown if no sizes were ever saved)
- `SIDEBAR_GROWTH_ICON` / `SIDEBAR_SHRINK_ICON` → icons shown next to the size changes

The columns of the explorer can be hidden by setting them to `false`:
- `SIDEBAR_SHOW_USAGE` → share of the current folder
- `SIDEBAR_SHOW_NAME` → name
- `SIDEBAR_SHOW_CHANGE` → size changes
- `SIDEBAR_SHOW_SIZE` → size
- `SIDEBAR_SHOW_ITEMS` → number of items in folders
- `SIDEBAR_SHOW_MODIFIED` → last modification date

The colors of the usage column depend on the percentage:
- `SIDEBAR_USAGE_COLORS` → list of `percentage: {R, G, B}`, on a single line
- `SIDEBAR_USAGE_GRADIENT` → blend the colors. Set it to `false` to use each color as is, from its percentage to the next one

For example, green under 25%, orange from 25% to 75%, and red above:
```bash
SIDEBAR_USAGE_COLORS = [0: {95, 215, 135}, 25: {255, 175, 95}, 75: {255, 95, 95}]
SIDEBAR_USAGE_GRADIENT = false
```

## Installation
### Arch Linux (AUR)
You can install Bonsai directly from the AUR:

```bash
# Using an AUR helper like yay
yay -S bonsai

# Using an AUR helper like paru
paru -S bonsai
```

### Other Linux distributions

Download the latest binary from the [releases](https://github.com/orrnithogalum/bonsai/releases), or build manually from source:
```bash
git clone https://github.com/orrnithogalum/bonsai.git

cd bonsai
mkdir build

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

./build/bonsai
```
