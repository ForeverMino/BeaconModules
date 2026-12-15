# Project Handoff — Beacon Ecosystem

## 1. Project Goals & Collaboration Preferences
- **Goal:** Build **Beacon**, a cross-platform **Personal Life OS** in **C++ / Qt 6 Quick (QML) / SQLite** with a cohesive **3D Neobrutalist Paper & Ink** aesthetic.
- **Repositories:**
  - `ForeverMino/Beacon` — Main app (`Financials` + `Health & Fitness` + responsive desktop & dedicated mobile UI).
  - `ForeverMino/BeaconModules` *(active workspace)* — Standalone sandbox for developing and polishing new modules cleanly (`Beacon::Notes`, now building `Beacon::Tasks`) before integrating into main `Beacon`.
  - `ForeverMino/portfolio` — Portfolio site with OS-aware dynamic GitHub Release downloads for Beacon.
- **Important Collaboration Rules:**
  - **Do NOT vibe-code / build ahead:** The user wants to learn and write the C++/QML themselves step-by-step. Guide, outline, and review — only write/push files directly when explicitly asked.
  - **Keep responses concise** at all times.
  - **Git workflow for live review:** Active development happens on branch `wip` in `BeaconModules` so `main` stays clean until a milestone is ready to squash/merge.

---

## 2. Architecture & Key Design Decisions

### Shared Core (`src/core/`)
- **`src/core/databasemanager.h` / `src/core/databasemanager.cpp`:** Static `Beacon::DatabaseManager` (`initialize()`, `database()`, `close()`) owning a single shared SQLite file (`beacon_modules.db`, `foreign_keys = ON`, `journal_mode = WAL`, `synchronous = NORMAL`, `busy_timeout = 5000`, one-time copy migration from legacy `notes.db`). Initialized in `main.cpp` before `{ QQmlApplicationEngine ... }` and closed *after* that scope so managers flush before SQLite shuts down.
- **`src/core/debouncedsaver.h` / `src/core/debouncedsaver.cpp`:** Reusable `Beacon::DebouncedSaver` (`400ms` single-shot `QTimer`, `std::unordered_set<int> m_dirtyIds`, `std::function<void(int)> m_saveFn`, `markDirty()`, `remove()`, `flush()` with `swap()`, auto-flushes in destructor). Shared by `NoteManager` and upcoming `TaskManager`.
- **`src/core/Theme.h` / `src/core/Theme.cpp`:** Official Beacon Paper & Ink Light/Dark palette including semantic tokens (`shadowInk`, `success`, `warning`, `danger`, `info`, `plum`, `slate`, plus `*Text` variants). Never use ad-hoc Tailwind/Material hex colors; use `BIcon` vectors (no raw emojis) and integer `font.pixelSize`.
- **No forced base classes:** Repositories and `QAbstractListModel`s stay separate per module (Qt MOC does not support `Q_OBJECT` on templates; schemas differ). Reuse happens via composition (`DatabaseManager`, `DebouncedSaver`, `Theme`, `qml/components/`).

### `Beacon::Tasks` Product Plan (2-Version Roadmap)
- **v1 (Current Target — Core Views + Projects + Subtasks):**
  - **Views:** `Inbox` (no project, no scheduled/due date), `Today` (`scheduledDate <= today || dueDate <= today`), `Upcoming` (future scheduled/due), `Projects` (custom color + live completion progress bar + Beacon pillar tag), `Logbook` (completed history + Clear Logbook).
  - **Key design choice:** Separate **`scheduledDate`** (*when you plan to do it*) from **`dueDate`** (*hard deadline*), Things 3 style.
  - **Schema (3 tables in `beacon_modules.db`):** `projects`, `tasks` (`projectId NULL` with `ON DELETE SET NULL`), `task_subtasks` (`ON DELETE CASCADE`). Designed so v2 columns plug in cleanly without rewrites.
- **v2 (Planned After v1):** Natural-language Quick-Add parser, recurring tasks, effort estimates + built-in Focus/Pomodoro timer, drag-and-drop reordering/rescheduling, Undo toast (`Ctrl+Z`), keyboard shortcuts, and `linkedNoteId` cross-linking to `Beacon::Notes`.

---

## 3. Completed Work

### `Beacon` (`main` @ `485249f`) & `portfolio` (`main` @ `aadcf47`) — Complete
- New minimal 3D icon across all platforms; executable renamed to `Beacon`; single-source `v0.2.1` versioning.
- Multi-platform GitHub Actions release pipeline (`beacon-releases`) with SHA-256 checksums and signed/zipaligned Android APK (`zipalign` + `apksigner`).
- Responsive desktop layouts + dedicated mobile UI (`qml/mobile/`, `Ctrl+M` desktop preview) + `BSettingsModal` spacing fix.
- Portfolio updated with OS-aware download button and dynamic latest release version.

### `BeaconModules` (`wip` @ `aea2fd8`; `main` @ `97f4a28`)
- **Phase 1 — Shared Core & Notes Refactor (100% Done):**
  1. Reorganized Notes into `src/modules/notes/` and updated `CMakeLists.txt`.
  2. Extracted `Beacon::DatabaseManager` and refactored `NoteRepository` + `main.cpp`.
  3. Extracted `Beacon::DebouncedSaver` and refactored `NoteManager`.
  4. Added semantic color tokens to `Theme`, added a **Notes | Tasks** `StackLayout` switcher + Light/Dark toggle in `Main.qml`, removed unused `m_deletedNotes` in `NoteListModel` and duplicate theme button in `qml/Notes/NotesView.qml`.
- **Phase 2 — `Beacon::Tasks` v1 (In Progress):**
  1. **Done:** `src/modules/tasks/tasktypes.h` (`Priority`, `Project`, `Subtask`, `SubtaskSummary`, `Task` with `isOverdue()`, `isToday()`, `isUpcoming()`, `isInbox()`).
  2. **Done:** `src/modules/tasks/taskrepository.h` & `src/modules/tasks/taskrepository.cpp` (all 3 tables, indexes, SQL `NULL` binding for unassigned `projectId`, full Projects/Tasks/Subtasks CRUD + aggregate counts).
  3. **Header Done:** `src/modules/tasks/projectlistmodel.h` (registered in `CMakeLists.txt`).

---

## 4. Current Work in Progress
- **Active repo & branch:** `BeaconModules` on **`wip`** (`aea2fd8`).
- **Active file:** User is implementing `src/modules/tasks/projectlistmodel.cpp` (currently a 6-line stub with `#include <projectlistmodel.h>` — needs to change to quotes `"projectlistmodel.h"` and implement all `ProjectListModel` methods with targeted `dataChanged()`).

---

## 5. Known Constraints & Gotchas
- **Strict compiler flags in `BeaconModules`:** `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` + Debug ASan/UBSan (`-fsanitize=address,undefined`). Watch member initializer order (`-Wreorder`) and declare `m_debouncedSaver` *after* models & repository so it flushes before they are destroyed.
- **Qt 6.10 `QSortFilterProxyModel`:** Use `beginFilterChange()` (before mutating filter state) and `endFilterChange(QSortFilterProxyModel::Direction::Rows)` (after) under `#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)` instead of deprecated `invalidateFilter()`.
- **Remote VM has no Qt 6 installed:** C++ and QML edits in the VM must be statically verified; the user compiles and tests locally on Linux in Qt Creator.
- **Git single-branch clone gotcha:** In fresh VMs, `BeaconModules` may clone with single-branch fetch (`+refs/heads/main:refs/remotes/origin/main`). Run `git config remote.origin.fetch '+refs/heads/*:refs/remotes/origin/*' && git fetch origin` to access `origin/wip`.
- **SQLite FK rule:** Always bind `projectId <= 0` as SQL `NULL` (`QVariant(QMetaType(QMetaType::Int))`), never `0`, because `PRAGMA foreign_keys = ON`.

---

## 6. Exact Next Steps (In Order)
1. **Finish Step 3.1 (`ProjectListModel`):** User implements `src/modules/tasks/projectlistmodel.cpp`, pushes to `wip` for review.
2. **Step 3.2 (`SubtaskListModel`):** Create `src/modules/tasks/subtasklistmodel.h/.cpp` (selected task's checklist + `currentSummary()`).
3. **Step 3.3 (`TaskListModel`):** Create `src/modules/tasks/tasklistmodel.h/.cpp` (all `Task` roles + formatted date display roles + targeted `dataChanged()`).
4. **Step 4 (`TaskFilterProxyModel`):** Create `src/modules/tasks/taskfilterproxymodel.h/.cpp` (`QSortFilterProxyModel` filtering by View `Inbox`/`Today`/`Upcoming`/`Project`/`Logbook`, `projectId`, priority, category, live search, and sorting).
5. **Step 5 (`TaskManager`):** Create `src/modules/tasks/taskmanager.h/.cpp` (`QML_ELEMENT`, `QML_SINGLETON`) wiring all models + `TaskRepository` + `Beacon::DebouncedSaver` + live view/project counts + CRUD `Q_INVOKABLE`s.
6. **Step 6 (`TasksView.qml`):** Build `qml/Tasks/TasksView.qml` (3-pane Paper & Ink UI: Views/Projects sidebar, Task feed + quick-add/search, Task Inspector + subtasks), register in `CMakeLists.txt`, and swap out the placeholder in `Main.qml`.
7. **Ship v1:** Test all views/CRUD/persistence/Dark Mode locally, squash/merge `wip` into `main` with clean commit(s), update `README.md`, then begin **v2** standout features.
