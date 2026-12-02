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
- Treemap view of the same data, as nested rectangles
- Built using **CMake** and **FTXUI** for a modern TUI experience
- Multi-threaded scan, with folder sizes kept in a tree for efficient lookups
- Sizes are the space really used on the disk (like `du`), not the length of the files
- Dynamic pie chart updates when navigating between folders in the sidebar  
- Pie chart highlighting when hovering over folders or files 
- Asynchronous UI rendering
- User customization via configuration file
- Fast fuzzy search of files and folders, by name or by path
- Ability to remove files / folders in the background, with sizes updated in real time

> [!TIP]
> You can check the scan progress in the top-right corner of your terminal.
> - If a status message is visible → the scanner is still running.
> - If nothing is displayed → the scan has completed.
> - The full pie chart is only displayed when the scanner has completed.

## Planned Features

- Translations?
- Windows port?

## Dependencies
Before compiling, make sure you have:

- rgb compliant terminal
- cmake and a c compiler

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
- `Y / N` → if prompted to confirm something: confirm / cancel
- `SUPPR` → delete the selected file / folder. If you quit before the end, bonsai finishes the deletion before closing
- `SHIFT + SUPPR` → delete the selected file / folder without confirmation
- `R` → refresh: scan again from the starting folder, current sizes stay displayed until it's done
- `1` to `6` → show or hide a column of the explorer, the number is in its label
- `O` → change the order of the explorer: default (folders first, then by size), name, change, size, items, modified. The label of the sorted column is colored
- `/` → search files and folders by name or by path, results are updated at each key press and displayed with their size:
  - `bon tui` → names that contain each word, letters don't have to be next to each other
  - `src/main` → same, inside of matching folders. Whole paths work too: `~/Documents/`
  - `UP / DOWN` arrows → select a result
  - `RIGHT / LEFT` arrows, `HOME / END` → move in the search bar
  - `RETURN` → open the selected folder, or the folder of the selected file
  - `ESCAPE` → close the search
- `T` → switch between the rings and the treemap
- `S` → save the current sizes, the size changes are then compared to them (once the scan has completed)
- `SHIFT + S` → save the current sizes without confirmation

### Mouse Controls
> [!WARNING]
> This app is designed to be keyboard-only, but ftxui does provide some mouse controls

- `SCROLL` → navigate menu
- `LEFT CLICK` → if promted: select button in a modal

## Configuration

The configuration file is created on first launch at `~/.config/bonsai/bonsai.toml`, in the [TOML](https://toml.io) format. Bonsai only writes to it to remember the order, the columns and the width of the explorer when you change them in the app, the rest of the file stays as you wrote it. The width is saved when closing bonsai.

Changes are applied as soon as the file is saved, except `app.scanner_threads` that is used from the next scan. If the new config is invalid, bonsai shows why and keeps using the previous one.

If you used a version with a `bonsai.conf` file, bonsai asks to convert it on the first launch:
- `confirm` → your settings are converted to `bonsai.toml`, and the old file is renamed to `bonsai.conf.old`
- `cancel` → the default config is used, and the old file is left as is. Delete `bonsai.toml` to be asked again

Bonsai shows how much each folder grew or shrank compared to the sizes saved in its cache:
- `app.enable_folder_size_percentages` → show the size changes
- `app.update_sizes_on_close` → save the new sizes when closing the app. Set it to `false` to keep comparing to the last saved sizes, and press `S` to save new ones (nothing is shown if no sizes were ever saved)
- `sidebar.colors.highlight` → color of the folders that aren't in the saved sizes
- `sidebar.icons.growth` / `sidebar.icons.shrink` → icons shown next to the size changes

The order of the explorer is `sidebar.sort`: `"default"` (folders first, then by size), `"name"`, `"change"`, `"size"`, `"items"` or `"modified"`.

The columns of the explorer can be hidden by setting them to `false` in `[sidebar.columns]`:
- `usage` → share of the current folder
- `name` → name
- `change` → size changes
- `size` → size
- `items` → number of files and folders in each folder, including everything in its subfolders
- `modified` → last modification date

These colors can be changed in `[sidebar.colors]`:
- `column_key` → number that shows or hides the column
- `highlight` → folders created since the last saved sizes, and label of the column the explorer is sorted by

The search takes the whole window. Set `search.fullscreen` to `false` to search in the sidebar, next to the chart.

The colors of the usage column depend on the percentage:
- `sidebar.colors.usage` → list of percentages and their color
- `sidebar.colors.usage_gradient` → blend the colors. Set it to `false` to use each color as is, from its percentage to the next one

For example, green under 25%, orange from 25% to 75%, and red above:
```toml
[sidebar.colors]
usage_gradient = false
usage = [
    { percentage = 0, color = [95, 215, 135] },
    { percentage = 25, color = [255, 175, 95] },
    { percentage = 75, color = [255, 95, 95] },
]
```

Sizes saved by older versions are ignored: size changes are shown again once new sizes were saved.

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
