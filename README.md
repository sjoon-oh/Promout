# Promout

Promout is a Qt/QML desktop application for managing reusable prompts. It is designed for users who frequently work with large language models and want a local-first way to organize, branch, edit, preview, copy, import, and export prompt assets.

Promout treats prompts as evolving tree-structured assets. A prompt can have child variants, copied branches, persisted overview positions, metadata, and reusable clipboard/export workflows.

## Features

Current MVP features:

- Local SQLite-backed prompt storage.
- Prompt navigator with searchable outline-style navigation.
- Overview graph for prompt branches.
- Dragged overview node positions persisted in the database.
- Popup editor for title, tags, description, and prompt body.
- Markdown-style prompt preview in the inspector.
- Text statistics for the current prompt and root-to-current prompt chain.
- Link statistics such as depth, parent count, child count, and tree-neighbor count.
- Clipboard actions:
  - copy current prompt body
  - copy root-to-current chain
  - choose specific prompt parts to copy
  - copy current prompt as Markdown
  - copy prompt path
- Prompt actions:
  - create root prompt
  - create branch
  - duplicate as sibling
  - delete prompt
  - move selected prompt under another prompt
  - copy/link a selected branch under another prompt by recursive deep copy
- File export:
  - export current prompt as `.txt`
  - export current prompt as `.md`
  - export the full SQLite database file
- File import:
  - replace the current local database with a selected Promout SQLite database file
- Generated application icon and small QML vector-style UI icons.
- Light/dark-aware blue-gray palette through `PromoutTheme.qml`.

## Build requirements

Assumed development environment:

- Qt 6.5 or newer
- CMake 3.21 or newer
- C++17 compiler
- Ninja or another CMake-supported generator

Qt modules used by the application:

- Core
- Gui
- Qml
- Quick
- QuickControls2
- QuickDialogs2
- Sql
- Test, only when `BUILD_TESTING` is enabled

## Build: Debug

Using the included CMake preset:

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

If CMake cannot find Qt, pass your Qt installation prefix:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x/<platform-or-compiler>
cmake --build build/debug
```

## Build: Release

Using the included CMake preset:

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release
```

Equivalent explicit commands:

```bash
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

If your local `CMakePresets.json` does not define a release preset yet, use the explicit commands above.

## Run

On macOS:

```bash
open build/debug/src/Promout.app
```

For diagnostics, run the internal executable from Terminal:

```bash
./build/debug/src/Promout.app/Contents/MacOS/Promout
```

On Linux and Windows, run the generated `Promout` executable from the corresponding CMake build output directory.

## Data storage

Promout stores its working SQLite database using Qt's application data location with this filename:

```text
promout.sqlite3
```

The exact directory is platform-dependent. During early development, close the application before deleting or replacing the database file.

Database import replaces the current local database. Export a database backup first if the current local data matters.

## Project layout

```text
.
├── CMakeLists.txt
├── CMakePresets.json
├── README.md
├── PROJECT_MANIFEST.txt
├── data/
│   └── icons/
├── scripts/
├── src/
│   ├── core/
│   ├── prompt/
│   ├── storage/
│   └── qml/
└── tests/
```

Important source areas:

- `src/core`: small application-level backend objects.
- `src/prompt`: prompt domain model, controller, repository, graph projection, and tree-related logic.
- `src/storage`: SQLite connection management.
- `src/qml`: QML user interface.
- `tests`: backend unit tests.

## Development notes

- QML owns presentation and interaction state.
- C++ owns prompt operations, persistence, import/export, copy-chain logic, and model updates.
- The current prompt structure is a strict tree. Multi-parent linking is represented by recursive branch copy, not by true graph edges.
- Overview node positions are persisted through `map_x` and `map_y` fields in the SQLite database.
- `Auto Align` clears persisted overview positions and returns the graph to the default layout.

## Version log

### 0.8.0

- Added persisted overview node positions in SQLite.
- Added generated Promout app icon and small QML vector-style UI icons.
- Added database import/export actions.
- Added compact text statistics for current prompt and root-to-current chain.
- Added Markdown-style prompt preview with smaller heading rendering.
- Moved prompt editing into a rounded popup editor.
- Kept the center workspace focused on the Overview graph.
- Added navigator and overview context menus.
- Added move and recursive branch copy/link actions.

### 0.7.x

- Added popup prompt editing.
- Added overview-focused layout.
- Added inspector status and preview cards.
- Added right-click prompt actions.

### 0.6.x

- Added custom blue-gray palette and rounded visual design.
- Added Overview/Editor tab experiments.
- Added graph node dragging, zooming, and auto-align behavior.

### 0.5.x and earlier

- Established the initial Qt/QML/CMake project structure.
- Added SQLite prompt persistence.
- Added prompt navigator, prompt editor, inspector, and clipboard workflows.
