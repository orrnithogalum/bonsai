# Bonsai

Bonsai is a terminal user interface (TUI) remake of GNOME Baobab, the disk usage analyzer.
It shows what takes space on your disk, directly in the terminal.

<p align="center">
  <img src="img/app.gif" alt="App preview" width="640">
</p>

- [Features](#features)
- [Installation](#installation)
- [Usage](#usage)
- [Controls](#controls)
- [Configuration](#configuration)

## Features

**Explore**
- Sidebar with the size, share, number of items and last modification of each file and folder
- Pie chart similar to GNOME Baobab, with one ring per level of folders
- Treemap view of the same data, as nested rectangles

**Search**
- Find any file or folder by its name or path, with results updated at each key press

**Keep track**
- See how much each folder grew or shrank since the last saved sizes
- Folders created since then are highlighted

**Clean up**
- Delete files and folders in the background, with sizes updated in real time

**Fast and customizable**
- Multi-threaded scan, the interface stays responsive while it runs
- Colors, icons, columns and charts can be changed in a configuration file, applied as soon as it's saved

Built with CMake and [FTXUI](https://github.com/ArthurSonzogni/FTXUI).

## Installation

> [!IMPORTANT]
> Your terminal needs:
> - true color (RGB) support
> - a [Nerd Font](https://www.nerdfonts.com), to display the default icons

### Arch Linux (AUR)

Use an AUR helper, like yay or paru:

```bash
yay -S bonsai
```

### Other Linux distributions

1. Download the latest `bonsai-<version>-linux-x86_64.tar.gz` from the [releases](https://github.com/orrnithogalum/bonsai/releases).
2. Extract it, and run bonsai from the extracted folder:

```bash
tar -xzf bonsai-*-linux-x86_64.tar.gz
cd bonsai-*-linux-x86_64/
./bonsai
```

> [!TIP]
> To run `bonsai` from any folder, copy it to your `PATH`:
> ```bash
> sudo install bonsai /usr/local/bin/
> ```

### Build from source

You need `git`, `cmake` (3.14 or newer) and a C++17 compiler, like `g++`. The libraries are downloaded by CMake.

```bash
git clone https://github.com/orrnithogalum/bonsai.git
cd bonsai

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

./build/bonsai
```

## Usage

```bash
bonsai             # scan the current folder
bonsai <path>      # scan another folder
bonsai --version   # print the version
```

> [!TIP]
> The top right corner of the terminal tells if the scan is still running. The chart is complete once this message is gone.

> [!NOTE]
> Network shares (NFS, SMB) and virtual filesystems (`/proc`, `/sys`) inside the scanned folder are skipped.

## Controls

### Navigation

| Key | Action |
|---|---|
| <kbd>↑</kbd> <kbd>↓</kbd> | Select a file or folder |
| <kbd>Enter</kbd> | Open the selected folder |
| <kbd>Backspace</kbd> or <kbd>Esc</kbd> | Go up a folder |
| <kbd>R</kbd> | Refresh: scan again from the starting folder |
| <kbd>Q</kbd> or <kbd>Ctrl</kbd> + <kbd>C</kbd> | Quit |

### Display

| Key | Action |
|---|---|
| <kbd>←</kbd> <kbd>→</kbd> | Resize the sidebar |
| <kbd>T</kbd> | Switch between the pie chart and the treemap |
| <kbd>1</kbd> to <kbd>6</kbd> | Show or hide a column, its number is in its label |
| <kbd>O</kbd> | Sort by the next displayed column. The label of the sorted column is highlighted |

### Search

Press <kbd>/</kbd> to search in the scanned folder:

| Search | Results |
|---|---|
| `bon tui` | Names that contain each word, their letters don't have to be next to each other |
| `src/main` | Same, but only inside matching folders |
| `~/Documents/` | Everything in this folder |

| Key | Action |
|---|---|
| <kbd>↑</kbd> <kbd>↓</kbd> | Select a result |
| <kbd>Enter</kbd> | Open the selected folder, or the folder of the selected file |
| <kbd>←</kbd> <kbd>→</kbd> <kbd>Home</kbd> <kbd>End</kbd> | Move in the search bar |
| <kbd>Esc</kbd> | Close the search |

### Files and sizes

| Key | Action |
|---|---|
| <kbd>Delete</kbd> | Delete the selected file or folder |
| <kbd>Shift</kbd> + <kbd>Delete</kbd> | Same, without confirmation |
| <kbd>S</kbd> | Save the current sizes, to [compare](#size-changes) the next ones to them |
| <kbd>Shift</kbd> + <kbd>S</kbd> | Same, without confirmation |

> [!CAUTION]
> Deleted files and folders don't go to the trash, they can't be recovered.

> [!NOTE]
> If you quit during a deletion, bonsai finishes it before closing.

### Prompts

| Key | Action |
|---|---|
| <kbd>←</kbd> <kbd>→</kbd> then <kbd>Enter</kbd> | Choose a button |
| <kbd>Y</kbd> / <kbd>N</kbd> | Confirm / cancel |
| <kbd>Esc</kbd> | Close |

### Mouse

> [!WARNING]
> Bonsai is made to be used with the keyboard, only these mouse controls are supported.

| Mouse | Action |
|---|---|
| Scroll | Move in the sidebar |
| Left click | Choose a button in a prompt |

## Configuration

Bonsai creates its configuration file on the first launch:

```
~/.config/bonsai/bonsai.toml
```

It's a [TOML](https://toml.io) file, where each setting is explained. The [default one](res/bonsai.default.toml) has all of them. Settings missing from your file keep their default value.

> [!TIP]
> Changes are applied as soon as you save the file, no need to restart bonsai.

> [!NOTE]
> Some settings can also be changed from within the app: the width of the sidebar, its sort order, and which columns are displayed. Bonsai saves them to the configuration file, so your setup is the same the next time you open it.
>
> All the other settings can only be changed in the configuration file.

### Scan

| Setting | Default | Description |
|---|---|---|
| `app.scanner_threads` | `0` | Number of threads, `0` to let bonsai choose. Used from the next scan |

### Sidebar

| Setting | Default | Description |
|---|---|---|
| `sidebar.width` | `40` | Width, saved when closing bonsai |
| `sidebar.sort` | `"default"` | `"default"` (folders first, then by size), `"name"`, `"change"`, `"size"`, `"items"` or `"modified"` |

Set a column to `false` in `[sidebar.columns]` to hide it:

| Column | Content |
|---|---|
| `usage` | Share of the current folder |
| `name` | Name |
| `change` | [Size change](#size-changes) |
| `size` | Size |
| `items` | Number of files and folders inside, including subfolders |
| `modified` | Date of the last modification |

### Search settings

| Setting | Default | Description |
|---|---|---|
| `search.fullscreen` | `true` | Hide the chart while searching. `false` searches in the sidebar |

### Size changes

Bonsai compares the size of each folder to the last saved one. By default, the saved sizes are in `~/.cache/bonsai/db.txt`.

| Setting | Default | Description |
|---|---|---|
| `app.enable_folder_size_percentages` | `true` | Compare the sizes |
| `app.update_sizes_on_close` | `true` | Save the sizes when closing bonsai |
| `app.sizes_path` | `"~/.cache/bonsai/db.txt"` | File of the saved sizes, its path starts with `/` or `~/` |
| `sidebar.growth_threshold_percentage` | `0.2` | Hide the changes up to this percentage |

> [!TIP]
> To compare to the same sizes for a longer time, set `app.update_sizes_on_close` to `false`, and press <kbd>S</kbd> when you want to save new ones.

> [!NOTE]
> Changing `app.sizes_path` doesn't move the file: move it yourself to keep your saved sizes. Bonsai never replaces a file that contains something else.

> [!NOTE]
> Nothing is displayed until sizes are saved for the first time. Sizes saved by bonsai v2.x.x are ignored.

### Colors

Colors are written `[R, G, B]`, from 0 to 255. These ones are in `[sidebar.colors]`:

| Setting | Default | Description |
|---|---|---|
| `highlight` | `[177, 185, 249]` | What stands out: folders created since the last saved sizes, and the label of the sorted column |
| `column_key` | `[182, 187, 255]` | Number in front of the other labels |
| `growth` | `[255, 175, 95]` | Change of a folder that grew |
| `shrink` | `[95, 125, 255]` | Change of a folder that shrank |
| `usage` | green, orange, red | Colors of the usage column, each one from a percentage |
| `usage_gradient` | `true` | Blend the colors of the usage column. `false` keeps each color until the next percentage |

<details>
<summary>Example: green under 25%, orange from 25% to 75%, red above</summary>

```toml
[sidebar.colors]
usage_gradient = false
usage = [
    { percentage = 0, color = [95, 215, 135] },
    { percentage = 25, color = [255, 175, 95] },
    { percentage = 75, color = [255, 95, 95] },
]
```

</details>

### Icons

These ones are in `[sidebar.icons]`. They can be any text, for example if you don't use a Nerd Font.

> [!TIP]
> The space between an icon and the text is part of the icon: `"> "` has one, `">"` has none.

| Setting | Displayed next to |
|---|---|
| `folder` / `selected_folder` | Folders |
| `file` / `selected_file` | Files |
| `symlink` / `selected_symlink` | Symbolic links |
| `back` | `..`, to go up a folder |
| `growth` / `shrink` | Size changes |
| `search` | The search bar |

The `selected_` ones are used for the selected file or folder.

### Chart

| Setting | Default | Description |
|---|---|---|
| `chart.max_generations` | `4` | Number of rings |
| `chart.max_size_threshold_percentage` | `2` | Hide what takes less than this percentage |
| `chart.min_slices` | `10` | Slices still displayed when everything is under this percentage |
| `chart.dim_factor` | `0.15` | How much the slices of subfolders are darkened |
| `chart.colors` | 10 colors | Colors of the slices |

### Updating from bonsai v2.x.x

> [!IMPORTANT]
> Bonsai v3.x.x replaces `bonsai.conf` with `bonsai.toml`, and asks to convert your old file on the first launch:
> - **confirm** → your settings are converted, and the old file is renamed to `bonsai.conf.old`
> - **cancel** → the default settings are used, and the old file isn't changed
>
> To be asked again after cancelling, delete `bonsai.toml`.
