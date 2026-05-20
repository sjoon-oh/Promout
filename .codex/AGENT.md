# Promout Agent Guidelines

**Promout** is a **C++17/Qt6.5+/SQLite desktop application** for managing reusable prompts as a branching tree with Markdown export/import support.

---

## 📋 Project Overview

- **Type**: Qt/QML desktop application (macOS, Windows, Linux)
- **Language**: C++17 backend + QML (Qt Meta Language) UI
- **Database**: SQLite with ordered schema migrations
- **Build System**: CMake 3.21+ with presets (debug/release)
- **Architecture**: Model-View-Controller pattern with transaction-protected operations
- **Version**: 0.9.6 (with prompt reference links support)

### Key Features
- Tree-structured prompt library stored in SQLite
- Markdown-format folder workspace import/export
- Full-text search (FTS5 with fallback)
- Command palette (Ctrl/Cmd+K) for prompt/command navigation
- Undo/redo for all core operations
- Prompt revisions with restore support
- Tag normalization and management
- Overview graph with persistent node positions
- Soft-delete Trash with restore capability
- **NEW**: Prompt reference links (aliases) with broken/circular link detection

---

## 🏗️ Project Structure Example

- Follow the overall code structure below. This is an example.
```
src/
  ├── core/
  │   └── appcore.cpp|.h      # App-level UI state (version, status messages)
  ├── prompt/
  │   ├── promptrepository.cpp|.h       # SQLite data layer (CRUD + transactions)
  │   ├── promptcontroller.cpp|.h       # Business logic + UI command handler
  │   ├── promptgraphmodel.cpp|.h       # Tree projection for Overview graph + search filtering
  │   ├── prompttreemodel.cpp|.h        # Tree projection for Navigator outline
  │   ├── promptnode.h                  # Prompt value type (id, title, body, tags, timestamps)
  │   ├── promptrevision.h              # Revision value type
  │   ├── promptcommandregistry.cpp|.h  # Command palette index (title, tags, body search)
  │   ├── promptmarkdownworkspace.cpp|.h # Markdown folder import/export + YAML frontmatter
  │   └── promptdatabasemigrator.cpp|.h # Schema migration v1-v8 with backup + rollback
  ├── storage/
  │   └── databasemanager.cpp|.h        # SQLite connection + FTS5 availability check
  ├── qml/
  │   ├── Main.qml                      # Root QML window + layout (Navigator, Overview, Inspector)
  │   └── components/
  │       ├── PromptNavigator.qml       # Tree outline (collapse, selection)
  │       ├── PromptMapView.qml         # Draggable Overview graph (zoom, pan, node positioning)
  │       ├── PromptInspector.qml       # Prompt preview + metadata (revisions, links, tags)
  │       ├── PromptEditor.qml          # Modal editor (title, body, tags, description)
  │       ├── CommandPalette.qml        # Ctrl+K command/prompt search (with / slash commands)
  │       ├── PromptNodeCard.qml        # Overview node visual
  │       ├── PromoutTheme.qml          # Color palette + typography
  │       ├── PromoutIcon.qml           # Icon resource wrapper
  │       ├── PromoutToolButton.qml     # Standard button component
  │       ├── StatusPanel.qml           # Status bar (version, schema version)
  │       └── PromoutMessageWindow.qml  # Modal confirmation/message dialogs
tests/
  ├── test_promptrepository.cpp         # Repository layer (CRUD, transactions, migrations, links)
  ├── test_promptgraphmodel.cpp         # Graph model (filtering, selection, layout)
  ├── test_promptcommandregistry.cpp    # Command registration + prompt jump search
  └── test_appcore.cpp                  # UI state
```

---

## 🔧 Build & Run

### **Debug Build** (with tests)
```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

### **Release Build**
```bash
cmake --preset release
cmake --build --preset release
```

### **Run**
```bash
# macOS
open build/debug/src/Promout.app

# Linux/Windows
./build/debug/src/Promout
```

---

## 📝 Code Standards

### **C++ Header Pattern**
```cpp
#pragma once

class ClassName
{
public:
    explicit ClassName(QObject *parent = nullptr);
    
    // Return nodiscard with optional std::optional<> or bool for success/failure
    [[nodiscard]] bool doSomething(QString *error_message = nullptr);
    [[nodiscard]] std::optional<Result> getRichResult(QString *error_message = nullptr);

private:
    QString member_with_underscore_;  // snake_case with trailing underscore
};
```

### **Error Handling Pattern**
```cpp
[[nodiscard]] bool doWork(QString *error_message = nullptr)
{
    if (failed) {
        if (error_message != nullptr) {
            *error_message = QStringLiteral("Human-readable error message");
        }
        return false;
    }
    return true;
}

// Usage
QString error;
if (!repository.doWork(&error)) {
    qWarning() << error;  // Log or propagate to UI
    return;
}
```

### **Qt Strings**
- Always use `QStringLiteral()` for compile-time constant strings
- Use `QStringLiteral("text")` for literals passed to functions
- Use `QString::arg()` for formatting, not `sprintf` or `std::format`

### **Transaction Pattern**
```cpp
QString error;
if (!repository.beginTransaction(&error)) {
    return false;  // Transaction failed
}

// Do multiple operations here
bool success = repository.operation1(&error) && repository.operation2(&error);

if (success) {
    success = repository.commitTransaction(&error);
} else {
    repository.rollbackTransaction();
}

return success;
```

### **Naming Conventions**
- **Member variables**: `snake_case_with_trailing_underscore_`
- **Functions/slots**: `camelCase()`
- **Constants**: `kConstantName` (inside functions/scopes)
- **Enums**: `PascalCase` values
- **Classes**: `PascalCase`

---

## 🗄️ Database & Schema

### **Transaction-Protected Operations**
- Seed database with initial root prompt
- Recursive subtree copy (bulk inserts)
- Soft-delete/restore/permanent-delete subtree
- Prompt link creation/unlinking
- Markdown import (merge/replace/under-node)
- Revision restore
- Bulk Overview auto-align coordinate reset

---

### **Temporary Database Pattern**
```cpp
// Each test gets a fresh QTemporaryDir
QTemporaryDir temp_dir;
PromptRepository repo;
QString error;

QVERIFY(repo.open(temp_dir.filePath(QStringLiteral("test.sqlite3")), &error));
QVERIFY(repo.initializeSchema(&error));
QVERIFY(repo.seedIfEmpty(&error));

// Test operations here
```

---

## 🎯 Common Tasks for Codex

### **Add a New Prompt Property**
1. Add field to `promptnode.h` (value type struct)
2. Add to `prompt_nodes` table in schema migration (promptdatabasemigrator)
3. Update `createNode()`, `createNodeWithMetadata()`, `updateNode()` in promptrepository
4. Add to Markdown YAML frontmatter (promptmarkdownworkspace)
5. Add tests in test_promptrepository.cpp

### **Add a QML Component**
1. Create `.qml` file in `src/qml/components/`
2. Keep logic minimal; call C++ backend via singletons: `PromptController`, `PromptGraphModel`, `AppCore`
3. Use PromoutTheme for colors/fonts
4. Test in Main.qml by importing and using the component
5. Follow existing component patterns (e.g., PromptNodeCard for reusable visuals)

### **Add a Database Migration**
1. Update `promptdatabasemigrator.cpp`:
   - Add a new `void applyMigrationVN()` function
   - Call it from `applyMigrations()` with version check
   - Increment `targetSchemaVersion()` return value
2. Update README.md schema table
3. Add test in test_promptrepository.cpp for fresh DB and legacy DB upgrade path
4. Verify backup is created before migration runs

### **Add a Command Palette Command**
1. Register in `promptcommandregistry.cpp`:
   ```cpp
   registry.registerCommand(QStringLiteral("my-command"), 
       QStringLiteral("Command Title"), 
       QStringLiteral("body"), 
       [](PromptController *ctrl) { ctrl->doSomething(); });
   ```
2. Update `promptcontroller.cpp` to implement the action
3. Add test in test_promptcommandregistry.cpp

### **Fix a Bug in Search/Filtering**
1. Reproduce in test_promptgraphmodel.cpp (add failing test first)
2. Fix in promptgraphmodel.cpp or promptrepository.cpp
3. Verify test passes and no regressions

### **Add Undo/Redo Support**
1. Emit `PromptController::operationExecuted(QUndoCommand *command)` signal
2. Create a `QUndoCommand` subclass for the operation (undo/redo reverses it)
3. Push to `QUndoStack` in controller
4. Test in test_promptcontroller or ui-level tests

---

## ⚠️ Important Constraints

### **Do NOT**
- Use `.arg(variable)` with user input without escaping (SQL injection risk in search)
- Hard-code file paths; use `QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)`
- Create loose threads; use `QThread` and signal/slot for thread communication
- Call blocking I/O on GUI thread; use async patterns or offload to worker threads
- Modify `prompt_nodes` without transaction protection for multi-step operations
- Assume FTS5 is available; always check with `isFullTextSearchAvailable()` and fallback

### **Must Do**
- Check migration version before accessing new schema fields
- Use `Q_INVOKABLE` for C++ methods called from QML
- Register C++ objects with `qmlRegisterSingletonInstance()` in main.cpp
- Return `[[nodiscard]]` from functions with success/failure indicators
- Emit signals for cross-thread communication (QML ↔ C++ backend)
- Write transaction-protected code for multi-step operations
- Add tests for new features before/while implementing them

### **Platform-Specific**
- **macOS**: Use `open build/debug/src/Promout.app` to run; script in `scripts/inspect_macos_bundle.sh` for bundle inspection
- **Windows**: Native sandbox or WSL2 (see README)
- **Linux**: Use Linux Landlock sandbox
- **Qt Style**: Do NOT force a style; let Qt choose platform default from user's installation

---

## 🔗 Reference Links

- **SQLite Schema**: See README.md "Database schema and migrations" section
- **Markdown Workspace Format**: README.md "Markdown workspace format" section
- **Build Requirements**: README.md lines 74–90
- **Version History**: README.md "Version log" (0.9.0 → 0.9.6 → ...)

---

## 💡 Design Patterns in Promout

### **Model-View-Controller**
- **Model**: `PromptRepository` (SQLite layer)
- **View**: QML components + Overview/Navigator
- **Controller**: `PromptController` (command dispatch + state sync)

### **Observer Pattern**
- C++ signals/slots for loose coupling
- `PromptGraphModel` and `PromptTreeModel` observe repository changes
- QML bindings observe C++ objects

### **Command Pattern**
- Command Palette uses command registry
- Undo/Redo stack uses QUndoCommand subclasses

### **Singleton Pattern**
- `AppCore`, `PromptController`, `PromptGraphModel` registered as QML singletons
- Accessed globally in QML as `PromptController.methodName()`

---

## 🚀 How Codex Should Approach Changes

1. **Read existing code** first – understand naming, patterns, error handling
2. **Follow the transaction pattern** – multi-step DB operations must be protected
3. **Update schema version** if adding new fields (with migration)
4. **Add README updates** if changing user-facing features
5. **Test on all platforms** before declaring done (macOS/Linux/Windows)
6. **Run `ctest`** to verify no regressions
7. **Keep QML logic light** – push business logic to C++

---

**Last Updated**: 2025-05-20 (v0.9.6, prompt links era)