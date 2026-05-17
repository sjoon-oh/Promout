# Promout

Promout is a Qt 6 / QML desktop application for managing reusable, branching prompt assets.

This snapshot is a local-first MVP foundation. It uses SQLite for prompt storage, keeps the left pane as an outline-style prompt navigator, uses the central workspace as a left-to-right prompt overview, and opens prompt editing in a rounded popup editor.

This is not a Kate fork and does not copy Kate, Kdenlive, or other KDE source code. The current layout only follows a conventional desktop application pattern used by editor-style apps: menu bar, left tool-view/sidebar, central editing workspace, optional right status pane, and bottom status bar.

## Assumptions

- Qt 6.5 or newer
- CMake 3.21 or newer
- C++17 compiler
- macOS as the primary development host, with Linux and Windows as later test targets
- SQLite via Qt's built-in `QtSql` module and SQLite driver
- Qt Quick Dialogs support for native/platform file export dialogs

## Current MVP behavior

- Conventional menu layout:
  - `File`: new root prompt, save, discard local edits, export `.txt`, export `.md`, quit
  - `Edit`: clipboard actions
  - `Prompt`: branch, duplicate-as-sibling, delete. The prompt delete shortcut is `Ctrl+Shift+Backspace`, with `Meta+Shift+Backspace` also handled on macOS.
  - `Help`: about dialog
- Left prompt navigator:
  - fixed-range sidebar width
  - uses Qt Quick Controls `ListView` + `ItemDelegate` over the prompt graph projection for a stable outline-style sidebar
  - avoids `TreeViewDelegate` for now because that path caused startup compatibility risk in the previous snapshot
  - search text is shared with the overview highlight state
  - right-click context menu for opening, editing, branching, duplicating, deleting, copying, moving the selected prompt under a target item, and copying/linking the selected branch under a target item
- Main workspace:
  - document toolbar with current prompt title/path/status on the left
  - Prompt, Export, and Copy drop-down menus on the right
  - center workspace is now the Overview graph; prompt editing opens in a rounded popup instead of a full-pane editor tab
  - overview view with compact bordered nodes, top-two-tag display, wheel zoom, drag repositioning, bottom-left Auto Align, and the Promout blue/blue-gray palette
  - bottom-left Overview quick actions create a root prompt or branch and then open the popup editor
- Double-clicking a node in the overview selects that prompt and opens the popup editor.
- Right-clicking an overview node opens the same node context menu as the navigator.
- The tree remains strict-one-parent. “Copy/Link Selected Branch Here” creates an iterative deep copy of the selected prompt subtree under the target item instead of creating a true multi-parent graph edge.
- Right inspector:
  - text metrics: character count, word count, estimated token count, UTF-8 byte size
  - link metrics: depth, parent count, direct child count, tree-neighbor count
  - Markdown-style prompt preview
  - bounded prompt path display with no horizontal scrolling
- Clipboard workflows:
  - copy current prompt body only
  - copy the full root-to-current chain
  - choose specific ancestors/current prompt parts with a checkbox dialog
  - copy current prompt as Markdown
  - copy the current prompt path
- Export workflows:
  - export current prompt body as `.txt`
  - export current prompt with Markdown metadata/body sections as `.md`
- The initial model is a strict tree: each prompt has at most one parent. Move changes the selected prompt's parent; Copy/Link preserves the original branch and creates a copied subtree under the chosen target.

## Color palette

Promout uses `src/qml/components/PromoutTheme.qml` as a semantic QML palette layer. The palette is derived from the provided neutral gray, blue-gray, bright blue, and muted blue ramps. Components use semantic roles such as `windowColor`, `pane`, `card`, `field`, `text`, `mutedText`, `border`, `accent`, `selection`, `hover`, and `edge` instead of raw colors.

The theme detects the active system appearance through `SystemPalette` and switches between light and dark variants. The dark variant uses blue-black surfaces, blue-gray borders, and a readable blue accent. The light variant uses soft blue-gray backgrounds with high-contrast dark text and the same blue accent family.

## Native look-and-feel notes

Promout uses Qt Quick Controls for common controls, menus, buttons, text fields, tabs, dialogs, and the navigator outline. The navigator uses `ListView` with `ItemDelegate`, which is less semantically rich than `TreeView` but more robust across Qt 6.5+ installations while still using standard Qt Quick Controls styling.

The custom prompt overview is still application-specific QML UI. It should be treated as native-inspired, not as a platform-native widget.

The v0.6.8 snapshot keeps this native-inspired direction and adds a Promout-specific semantic color palette derived from the supplied neutral, blue-gray, and blue ramps. The palette is applied through `PromoutTheme.qml` and supports both light and dark system appearances without relying on pure white/gray-only surfaces. Active states use a blue accent, while text/background choices keep black-and-white contrast readable.

## Layout

```text
Promout/
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── LICENSES/
├── cmake/
│   └── modules/
├── data/
│   └── icons/
├── src/
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── core/
│   │   ├── appcore.cpp
│   │   └── appcore.h
│   ├── prompt/
│   │   ├── promptcontroller.cpp/.h
│   │   ├── promptgraphmodel.cpp/.h
│   │   ├── prompttreemodel.cpp/.h
│   │   ├── promptnode.h
│   │   └── promptrepository.cpp/.h
│   ├── storage/
│   │   └── databasemanager.cpp/.h
│   └── qml/
│       ├── Main.qml
│       └── components/
│           ├── CustomCopyDialog.qml
│           ├── PromptEditPopup.qml
│           ├── PromptEditor.qml
│           ├── PromptInspector.qml
│           ├── PromptMapView.qml
│           ├── PromptNavigator.qml
│           ├── PromoutTheme.qml
│           ├── PromptNodeCard.qml
│           ├── PromptOutlineView.qml
│           └── StatusPanel.qml
└── tests/
    ├── CMakeLists.txt
    ├── test_appcore.cpp
    └── test_promptrepository.cpp
```

## Build

From the project root, using the included presets:

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Equivalent explicit commands:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

If CMake cannot find Qt, configure with Qt's install prefix:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/<compiler-or-platform>
cmake --build build/debug
```

## Run

On macOS, CMake creates an `.app` bundle. Configure can create the bundle directory and `Info.plist` before the actual executable exists, so always run the build step before opening the app.

```bash
open build/debug/src/Promout.app
```

Or run the internal executable directly to see terminal diagnostics:

```bash
./build/debug/src/Promout.app/Contents/MacOS/Promout
```

If the Dock icon appears and then closes, run the internal executable from Terminal. A QML loading error or missing Qt runtime/plugin message will usually be printed there.

If Finder says that the executable is missing, inspect the bundle:

```bash
./scripts/inspect_macos_bundle.sh build/debug/src/Promout.app
cmake --build build/debug --target Promout --verbose
```

On Linux and Windows, CMake produces the platform's normal executable output named `Promout`.

## Data location

Promout stores the SQLite database under Qt's `QStandardPaths::AppDataLocation` using the filename:

```text
promout.sqlite3
```

The exact directory is platform-dependent. The UI no longer displays the full database path by default. For testing or resetting during early development, close the app and delete that database file.

## Design notes

- `src/core` contains small application-level backend logic.
- `src/prompt` contains prompt-domain logic: tree model, graph projection model, controller, repository, and value type.
- `src/storage` contains SQLite connection management.
- `src/qml` contains presentation code.
- `PromptGraphModel` exposes both the left outline projection and the center left-to-right map projection to QML.
- `PromptTreeModel` remains in the source tree as an experimental QAbstractItemModel-based tree implementation, but it is not wired into the v0.8.0 UI path.
- `PromptController` exposes user actions to QML and keeps QML away from direct database access.
- `PromptRepository` owns the SQLite schema and persistence operations.
- The copy-chain logic is intentionally in C++ so QML does not need to understand prompt ancestry or composition semantics.
- `tests` links the backend library, so C++ logic can be tested without starting the GUI.
- The current tree model can later be extended with a `prompt_edges` table if Promout needs true DAG/graph relationships such as reusable prompt blocks or cross-references.
- macOS bundle identifier is currently `com.promout.app`; replace it later if you want a domain-owned reverse-DNS identifier.

## Dependency notes

The skeleton uses Qt modules: Core, Gui, Qml, Quick, QuickControls2, QuickDialogs2, Sql, and Test for unit tests. No KDE Frameworks, Kate code, Kdenlive code, MLT, or FFmpeg is included.

Check the license terms of your Qt installation before distributing a closed-source build. A common closed-source path is a commercial Qt license, or LGPL-compliant dynamic linking where applicable.


## Version 0.8.0 notes

- The full-pane Editor tab was removed from the main workspace.
- Prompt editing now happens in `PromptEditPopup.qml`, a rounded Qt Quick Controls `Popup` designed to feel like a small calendar-style editing bubble.
- The center workspace remains the Overview graph.
- New Root, New Branch, Overview double-click, and navigator context-menu `Edit…` open the popup editor.
- The Inspector now includes current-prompt and root-to-current-chain text statistics.
- Large counts are displayed with compact decimal units such as `4.7K` and `1.2M`.
- The Markdown-style preview uses a compact internal rich-text renderer so headings do not dominate the preview card.
- Database backup/export and database import/replace actions were added to the `Import` and `Export` menus.
- A generated Promout app icon was added under `data/icons` and wired into the macOS bundle and window icon resource.

- Overview node positions are now persisted in SQLite through `map_x` / `map_y` columns on `prompt_nodes`; dragged graph locations survive app restart.
- `Auto Align` now clears persisted node positions and returns the Overview graph to the deterministic layout.
- The toolbar, navigator, overview nodes, and inspector sections now use small black/white-safe QML vector-style line icons via `PromoutIcon.qml`.
- `PromoutToolButton.qml` centralizes rounded icon + text toolbar button rendering for the header and overview action strip.

Database import replaces the current local SQLite file. Export a database backup first if the current local data matters.
