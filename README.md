# Promout

Promout is a local-first Qt/QML desktop application for managing reusable prompts. It stores prompts as a branching tree in SQLite and can now exchange that library with a deterministic Markdown-folder workspace format.

## What Promout does

Promout is designed for people who reuse and evolve prompts across LLM workflows. It lets you organize prompts as tree-structured assets, branch a prompt into specialized variants, preview/copy assembled prompt text, and keep the library offline on your machine.

Current features include:

- SQLite-backed local prompt library with ordered schema migrations, migration backups, soft-delete Trash, prompt revision history, and transaction-protected multi-step mutations.
- Prompt tree navigator, animated branch overview graph, and Ctrl/Cmd+K command palette for commands and prompt jumps.
- Full-text prompt search across titles, bodies, descriptions, and normalized tags. Promout uses SQLite FTS5 when the bundled SQLite build supports it and falls back to deterministic SQL filtering when FTS5 is unavailable.
- Search filter modes for only matches, matches plus ancestors, and matching subtrees, with result counts and previous/next result navigation shared by the outline and overview graph.
- Normalized tag management with tag autocomplete, tag filtering, rename, merge, and delete operations.
- Persisted graph node positions with adaptive auto-align that wraps long sibling/root lists across the canvas.
- Modal child-window prompt editor for title, tags, description, and body.
- Prompt revision history for meaningful edits, with old-revision viewing and restore support.
- Library intelligence panel in the inspector: global library size stats, popular prompts (click to focus), per-root tree breakdown, and weekly usage timeline based on local copy events.
- Markdown-style prompt preview in the inspector.
- Current-prompt and root-to-current text statistics.
- Clipboard actions for current prompt, rendered root-to-current chain, selected chain parts, Markdown, and prompt path.
- Prompt actions for root creation, branching, sibling duplication, soft delete to Trash, restore, permanent deletion with confirmation, moving under another node, and transaction-protected recursive branch copy. Creation actions open the editor only for the newly created prompt.
- Undo/redo for core prompt actions including create, edit/rename/tag changes, tree move, sibling duplicate, recursive branch copy, soft delete, restore, and Overview position changes.
- SQLite database backup import/export.
- Markdown workspace import/export:
  - export all prompts as a Markdown folder
  - export selected subtree as a Markdown folder
  - export selected prompt as a Markdown file
  - import Markdown folders by merge, replace, or under the selected node
- Light/dark-aware blue-gray application palette.
- Generated application icon and small QML vector-style UI icons.

## Markdown workspace format

Markdown workspace export is deterministic and Git-friendly.

Promout exports tree prompts as directory-per-node folders:

```text
workspace/
└── 000-root-title--idprefix/
    ├── prompt.md
    └── 000-child-title--idprefix/
        └── prompt.md
```

Each `prompt.md` contains YAML frontmatter followed by the prompt body:

```markdown
---
id: "prompt-id"
title: "Prompt title"
parent_id: "parent-id"
description: "Prompt description"
tags:
  - "tag"
created_at: "2025-01-01T00:00:00.000Z"
updated_at: "2025-01-02T00:00:00.000Z"
sort_order: 0
map_x: 120
map_y: 240
---
Prompt body starts here.
```

Import behavior:

- Missing IDs are generated.
- Conflicting IDs are regenerated during merge/import-under-selected.
- Duplicate titles under the same target parent are renamed with an imported suffix.
- Invalid frontmatter reports an import error and prevents partial replacement.
- Replace-library import runs inside a transaction and clears the current library only after the Markdown folder parses successfully.

## Build requirements

- Qt 6.5 or newer
- CMake 3.21 or newer
- C++17 compiler
- Ninja or another CMake-supported generator

Qt modules used:

- Core
- Gui
- Qml
- Quick
- QuickControls2
- QuickDialogs2
- Sql
- Test, only when `BUILD_TESTING` is enabled

## Build: Debug

Using presets:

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

Using presets:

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

## Run

macOS:

```bash
open build/debug/src/Promout.app
```

For diagnostics:

```bash
./build/debug/src/Promout.app/Contents/MacOS/Promout
```

Linux/Windows: run the generated `Promout` executable from the corresponding build output directory.

## Data storage and safety

Promout stores its working SQLite database through Qt's application data location using this filename:

```text
promout.sqlite3
```

Database import replaces the current local database file, so export a backup first if the current local data matters. Markdown replace-library import also attempts to create a database backup before replacing prompt contents. Prompt deletion is soft-delete by default: prompts and their subtrees are moved to Trash and hidden from the normal Library view. Trash supports restore and confirmation-gated permanent deletion. Multi-step delete/restore/permanent-delete operations run inside transactions.

## Database schema and migrations

Promout uses ordered SQLite migrations instead of ad-hoc table/column creation. The current schema target is version `11`, tracked in the `app_metadata` table using the `schema_version` key. Applied migrations are also recorded in `schema_migrations`.

Schema versions:

| Version | Purpose |
| --- | --- |
| 1 | Initial `prompt_nodes` schema plus migration metadata tables. |
| 2 | Adds persisted Overview map coordinates (`map_x`, `map_y`) and prompt indexes. |
| 3 | Records current schema target metadata and Promout database identity fields. |
| 4 | Adds `deleted_at` and Trash-related indexes for soft delete / restore workflows. |
| 5 | Adds `prompt_revisions` for prompt version history and restore workflows. |
| 6 | Adds optional SQLite FTS5 full-text indexing for active prompts, with SQL fallback when FTS5 is unavailable. |
| 7 | Adds normalized `tags` and `prompt_tags` tables while keeping the legacy `prompt_nodes.tags` cache for Markdown/QML/FTS compatibility. |
| 8 | Adds `prompt_links` for true prompt reference/alias nodes that point to original prompts without duplicating body content. |
| 9 | Adds `prompt_usage_events` for local usage analytics (copy counts, copied character/token estimates, timeline aggregation). |
| 10 | Adds persisted analytics rollups (`prompt_usage_daily`, `prompt_usage_totals`) for faster inspector metrics and timeline queries. |
| 11 | Adds persisted prompt lock state (`prompt_nodes.is_locked`) so navigator/map lock behavior survives restart. |

The v7 tag migration parses old comma-separated prompt tags into normalized `tags` and `prompt_tags` rows. The `prompt_nodes.tags` column remains as a deterministic comma-separated cache so existing Markdown exports, QML roles, revisions, and FTS indexing remain compatible. Repository tag operations keep this cache synchronized.

The v8 prompt link migration stores alias/reference relationships in `prompt_links`. Linked prompt rows keep their own tree position and alias title, while body/description/tags are resolved from the original prompt at display/copy time. Markdown export materializes linked content for Git-friendly portability; SQLite remains the source of truth for preserving true alias relationships.

The v6 FTS5 index is optional. When FTS5 is available, Promout creates `prompt_nodes_fts` and database triggers that keep it synchronized with active prompt rows. Soft-deleted prompts are removed from the active search index and restored prompts are reinserted. When FTS5 is unavailable, migration still succeeds and repository search uses SQL `LIKE` fallback over the same fields.

Fresh databases start at version `0` and apply all migrations in order. Older databases that predate migration metadata are treated as legacy version `0`; migrations are idempotent, so existing `prompt_nodes` data is preserved while missing columns/indexes/metadata are added.

Before upgrading an existing Promout database, Promout creates a migration backup next to the database file using this pattern:

```text
promout.sqlite3.migration-v<from>-to-v<target>-<timestamp>.bak
```

Migration steps run inside a SQLite transaction. If any migration step fails, Promout rolls back the partial schema changes and leaves the migration backup in place for recovery.

Additional multi-step prompt operations also use SQLite transactions. Current transaction-protected operations include initial seed creation, recursive subtree copy, soft-delete subtree moves, restore, permanent deletion, revision writes/restores, bulk Overview auto-align coordinate reset, and Markdown workspace import. This prevents partial copied subtrees, half-deleted Trash operations, or half-applied imports from remaining after an operation fails.

The application status bar and About dialog display the application version and the active database schema version.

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
- `src/prompt`: prompt domain model, controller, repository, Markdown workspace import/export, graph projection, and tree-related logic.
- `src/storage`: SQLite connection management.
- `src/qml`: QML user interface.
- `tests`: backend unit tests.

## Version log

### 0.9.6.2

- Improved large-library responsiveness in the Overview and Navigator paths by reducing repeated rebuild/lookups and tightening model update behavior.
- Optimized Overview edge rendering by batching endpoint resolution and throttling repaint frequency, and added viewport-aware node visibility to reduce off-screen rendering cost.
- Added richer Overview motion behavior: animated fit-to-selection camera movement, staged relayout choreography, selected-path edge pulse/glow, and semantic edge transition states during layout settle.
- Added Overview layout-mode switching with presets (Explore/Structure/Rings/Grid), plus force-layout guardrails using a configurable node cap and performance toggle.
- Added node position locking in the Overview so locked nodes stay anchored during auto-align and subsequent relayouts.
- Added incremental relayout behavior on branch collapse/expand to preserve unaffected map regions while updating the changed subtree.
- Added workspace snapshots for the Overview map (save/load/delete) that preserve layout mode, filters, visibility, lock/collapse state, and stored node coordinates.
- Added shift-drag multi-select with batch map actions (hide, lock, collapse), plus direct node context actions for hide and collapse/expand.
- Added a map-side node pane with search, hidden-node recovery, and structured map filter operators (`tag:`, `title:`, `path:`, `id:`, `linked:`, `locked:`, `hidden:`).
- Improved revision comparison UX: Current vs Revision panes are now aligned in a synchronized side-by-side diff view with per-line added/deleted/modified highlighting.
- Added a lightweight approximate memory usage indicator in the navigator footer for quick runtime health checks.
- Refined search behavior to prefer FTS5 when available and use deterministic local matching fallback behavior when full-text indexing is unavailable.

### 0.9.6

- Added true prompt reference/alias links via the new `prompt_links` schema migration.
- Kept explicit deep-copy branch behavior separate from reference creation: UI labels now distinguish “Link Selected Prompt Here” and “Copy Branch Here”.
- Added linked prompt status in the inspector and Overview cards, including Open Original and Unlink actions.
- Updated copy/render/search paths to use effective linked content and report broken/circular reference cases instead of silently duplicating stale data.
- Added repository and command-registry tests for link creation, unlinking/materialization, delete protection, alias-chain normalization, and command registration.

### 0.9.5

- Added a Ctrl/Cmd+K command palette that searches registered commands and prompts by title, tag, body excerpt, and path.
- Added command palette actions for prompt creation, child creation, rename/edit, move target picking, clipboard copy, rendered-chain copy, exports, Markdown import, settings, Trash, and Library navigation.
- Added prompt jump results and command registry tests for required command registration and context-sensitive enablement.

### 0.9.4

- Refined adaptive Overview auto-align into a rounded, right-growing tree layout that fans large child sets around their parent.
- Added bouncier graph-card movement and creation animations plus fading ghost cards for disappearing nodes.
- Made Overview edges follow cards continuously while a node is dragged, before the saved position is committed.
- Matched the zoom badge height to the Overview action buttons and removed the redundant in-content editor close button.

### 0.9.3

- Decoupled navigator collapse from Overview map layout so folding outline branches no longer moves or hides canvas nodes.
- Replaced the old single-column automatic Overview layout with a deterministic adaptive layout that wraps long sibling lists and root forests across the available canvas.
- Added fluent Overview node motion/entry animations and edge fade pulses for generated, moved, and auto-aligned prompts.
- Added graph-model regression tests for collapse-stable Overview layout and adaptive sibling wrapping.

### 0.9.2

- Fixed root prompt creation with empty tags by guaranteeing that normalized tag caches are stored as non-null empty strings instead of SQL NULL.
- Added a repository regression test for creating a root prompt with empty title/description/tag text.

### 0.9.1

- Fixed prompt creation actions so Root/Branch/New Branch Here edit the newly created prompt only after creation succeeds, avoiding stale-current-selection editing.
- Added explicit no-selection behavior: Promout now starts without auto-selecting the first prompt, and clicking blank outline/Overview space or pressing Escape clears the current selection.
- Added a graph-model regression test for clearing selection.

### 0.9.0

- Added normalized `tags` and `prompt_tags` tables through schema migration v7 while preserving the old comma-separated prompt tag cache for compatibility.
- Added tag autocomplete in prompt editors and tag filtering in the navigator.
- Added tag rename, merge, and delete operations with confirmation for destructive tag removal/merge flows.
- Added repository and graph-model tests for tag migration, tag operations, tag cache synchronization, and tag filtering.

### 0.8.9

- Added optional SQLite FTS5 full-text search over prompt titles, bodies, descriptions, and tags.
- Added repository-level fallback search for SQLite builds without FTS5 and synchronized the FTS index through prompt insert/update/trash/restore/delete triggers.

### 0.8.8

- Replaced highlight-only search with real filtering in the navigator outline and Overview graph.
- Search now matches prompt title, body, description, and tags with case-insensitive token matching.
- Added search modes for only matches, matches with ancestors, and matching subtrees.
- Added debounced search input, result counts, no-result empty states, and previous/next match navigation.
- Added `PromptGraphModel` tests covering field matching, filter modes, result ordering, navigation, and selection preservation.

### 0.8.7

- Replaced internal QML popup/dialog surfaces with application-modal child windows for prompt editing, custom copy selection, revision detail viewing, confirmations, and About.
- The main application window is blocked while these child windows are open.
- Kept native file/folder dialogs for file-system import/export flows.

### 0.8.6

- Added schema migration v5 with the `prompt_revisions` table.
- Meaningful edits now store the previous prompt title, body, description, and tags as a revision.
- Added revision list and side-by-side current/revision viewing in the inspector.
- Added restore-from-revision support with undo/redo integration.
- Added repository tests for revision creation and restore.

### 0.8.5

- Hardened the application-layer undo/redo command stack.
- Added undo/redo coverage for edit/rename/tag changes, tree moves, sibling duplication, recursive branch copy, soft delete, restore from Trash, and Overview position changes.
- Added explicit redo shortcuts for Ctrl+Shift+Z, Cmd+Shift+Z, and Ctrl+Y in addition to Qt's standard redo binding.
- Undoing a restore now returns the UI to Trash mode and selects the re-trashed prompt; redoing the restore returns to the Library view.
- Added broader controller-level undo/redo regression tests.

### 0.8.4

- Added `deleted_at` soft-delete support through schema migration v4.
- Normal Library view now hides trashed prompts; the Navigator can switch between Library and Trash.
- Added restore from Trash and confirmation-gated permanent deletion.
- Repository delete/restore/permanent-delete subtree operations are transaction-protected.
- Added subtree-count display before moving prompts to Trash or permanently deleting them.
- Added application-layer undo/redo stack for core prompt operations: create, edit, move, duplicate, recursive branch copy, soft delete, and restore.
- Added Undo/Redo menu actions and shortcuts.
- Added repository tests for soft delete, restore, permanent deletion, and controller undo/redo basics.

### 0.8.3

- Added transaction-protected recursive subtree copy in the repository layer.
- Added transaction wrappers for seed creation, subtree delete, and bulk Overview auto-align coordinate reset.
- Added UI confirmation before prompt deletion from toolbar, navigator, Overview, and delete shortcuts.
- Added a regression test proving a failed recursive subtree copy rolls back partial inserted nodes.
- Exposed application version and database schema version in the GUI status bar and About dialog.
- Synchronized the runtime application version with the CMake project version.

### 0.8.2

- Added ordered SQLite schema migrations.
- Added `app_metadata` and `schema_migrations` migration tracking.
- Added backup-before-migration behavior for existing databases.
- Added migration transaction rollback on failure.
- Added migration tests for fresh databases, legacy databases, backup creation, and future-version rejection.

### 0.8.1

- Added deterministic Markdown workspace export for full libraries and selected subtrees.
- Added selected-prompt Markdown export with YAML frontmatter.
- Added Markdown folder import modes: merge, import under selected prompt, and replace library.
- Added conflict handling for missing/conflicting IDs and duplicate sibling titles during Markdown import.
- Added transaction-backed Markdown import and repository transaction helpers.
- Added Markdown import/export round-trip tests.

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

### 0.7.x and earlier

- Established the initial Qt/QML/CMake application structure.
- Added SQLite prompt persistence, navigator, editor/inspector concepts, overview graph, palette, icon, and clipboard workflows.
