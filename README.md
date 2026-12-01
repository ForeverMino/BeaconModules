# BeaconModules

Standalone, cross-platform **Modern C++20 & Qt 6 (Qt Quick / QML)** productivity modules built cleanly from scratch for the **Beacon** application suite.

Every module follows a strict, decoupled architecture (`Types → QAbstractListModel → SQLite Repository → QML Singleton Manager → Beacon UI`) designed for drop-in reuse across desktop and mobile platforms.

---

## Screenshots

### Notes Module — Light Mode (Rich Text, File Card & PDF Preview)
![Beacon Notes Light Mode](docs/notes-light.png)

### Notes Module — Dark Mode (Inline Image Preview)
![Beacon Notes Dark Mode](docs/notes-dark.png)

---

## Implemented Modules

### 1. Notes (`Beacon::Notes`) — `v0.4`
A rich-text notes module with SQLite persistence, debounced auto-save, and inline cross-platform attachment previews.

- **Rich-Text Editing:** Live formatting (**Bold**, *Italic*, <u>Underline</u>) with standard keyboard shortcuts (`Ctrl+B`, `Ctrl+I`, `Ctrl+U`) using Qt 6's `cursorSelection` API.
- **SQLite Persistence:** Parameterized queries with `PRAGMA foreign_keys = ON`, `PRAGMA journal_mode = WAL`, and cascading deletes (`ON DELETE CASCADE`) for attachments.
- **Debounced Auto-Save:** 400ms single-shot `QTimer` with dirty-ID batching and guaranteed flush on shutdown.
- **Inline Attachments & Cross-Platform Previews:** Drag-and-drop or file picker insertion at the cursor, clickable to open in the native OS viewer, with live Light/Dark theme regeneration:
  - **Images:** Inline scaled preview, click to open full resolution.
  - **PDFs:** Page 1 rendered via `Qt6::Pdf` (`QPdfDocument`) framed inside a Beacon card with a metadata footer — guarded by an optional CMake compile flag (`BEACON_HAS_QTPDF`) so mobile builds remain clean.
  - **Videos:** Silent frame extraction via `Qt6::Multimedia` (`QMediaPlayer` + `QVideoSink`) rendered in a 16:9 landscape card with a centered play indicator.
  - **Generic Files & Fallback:** Custom `QImage` + `QPainter` Beacon card displaying the extension badge, elided filename, and formatted file size.
- **Beacon Design System:** Shared `Theme` singleton supporting instant Light/Dark mode switching, custom 2D Canvas vector icons (`BIcon` / `BIconButton`), RTL-ready mirroring, and reusable primitives (`BCard`, `BButton`, `BTextInput`, `BScrollBar`).

---

## Architecture

```text
src/
├── core/                    # Shared Beacon Theme & color palettes
└── modules/
    ├── notetypes.h          # Pure C++ data structs & enums (Beacon::Notes)
    ├── notelistmodel.*      # QAbstractListModel wrapping std::vector<Note>
    ├── attachmentlistmodel.*# QAbstractListModel for note attachments
    ├── noterepository.*     # Pure C++ SQLite CRUD layer (named connections)
    ├── thumbnailgenerator.* # Cross-platform PDF, video & Beacon card renderer
    └── notemanager.*        # QML_SINGLETON orchestrator & debounced auto-save
qml/
├── components/              # Reusable Beacon UI primitives (BCard, BButton, BIcon, ...)
└── Notes/
    └── NotesView.qml        # Declarative Notes view
```

---

## Tech Stack & Engineering Standards

- **Language:** C++20
- **Framework:** Qt 6 (`Quick`, `Sql`, `Multimedia`, optional desktop `Pdf`)
- **Database:** SQLite (via `Qt6::Sql`)
- **Build System:** CMake (`qt_add_qml_module`)
- **Code Quality:** Built with `-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor` and verified in Debug builds with AddressSanitizer & UndefinedBehaviorSanitizer (`-fsanitize=address,undefined`).

---

## Building from Source

### Requirements
- CMake 3.16+
- C++20 compiler (GCC / Clang / MSVC)
- Qt 6.10+ (`Quick`, `Sql`, `Multimedia`; optional `Pdf` on desktop)

### Build Commands
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/appBeaconModules
```

---

## Roadmap

- [x] **Notes (`Beacon::Notes`)** — Rich text, SQLite, debounced auto-save, cross-platform attachment previews, Beacon Light/Dark UI
- [ ] **Tasks (`Beacon::Tasks`)** — Task management with `QSortFilterProxyModel` (filtering, live search, sorting), priorities, due dates, and SQLite persistence
- [ ] Additional standalone Beacon modules

---

## Author

**Michael Adel Samy** — [Portfolio](https://michael-adel.vercel.app) · [GitHub](https://github.com/ForeverMino)
