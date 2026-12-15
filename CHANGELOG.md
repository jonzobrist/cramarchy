# Changelog

## 1.4.0-dev · in progress

- Added per-tab suspension to the adaptive task manager. A manual request still checks for drafts, activity and keep-active sites.
- Route tab and space actions through [local commands](docs/COMMANDS.md). Checkpoint batch operations before releasing pages.
- Bound the SQLite save queue, enabled write-ahead logging for live sessions and added tests for short writes, interrupted transactions, pinned readers and stale journals.

- Added display-free doctor and system memory reports, plus an offline opt-in SQLite migration and rollback. See [storage and recovery](docs/STORAGE.md).
- Moved ordinary page ownership into a Qt host, routed single-tab archive and restore through commands, and introduced persistent space and profile keys.
- Update individual sidebar rows for title and mute changes. Queue routine SQLite updates and checkpoint a suspension before discarding its renderer.
- Added a storage matrix, measured responsiveness, checked private launches during SQLite use and expanded the standalone Chromium extension control.

## 1.3.2 · launcher compatibility

- Handle help and version without a display. Recognize Omarchy private flags before regular window handoff. Invalid launches fail without opening links.
- Test concurrent launches, unavailable D-Bus, legacy and current data roots, read-only sessions and interrupted saves with isolated browser processes.

## 1.3.1 · standalone baseline

- Established the independent ARM64 Linux source tree and Cramarchy icon.
- Pinned the selected CraCore code, tests, fixtures and notices.
- Added opt-in memory-aware tab suspension with position and zoom recovery. Open Shift+Esc to configure it.
- Retained the existing profile and sidebar locations and the 1.3 feature inventory.

## 1.3.0 · historical milestone

- Added per-space profiles, Peek, Little Windows, link routing, scoped search, extension management, Boosts, Reader, region capture and background page controls.
- Recorded the [engine API comparison](docs/ENGINE-COMPATIBILITY.md) and [architecture baseline](docs/reviews/1.3-architecture.md).

Earlier development took place inside the original Cra checkout. This repository starts with the standalone baseline.
