# Changelog

## 1.4.0-dev · in progress

- Organize tabs in nested folders, Ctrl-click to move several tabs, and drop them onto folders or space icons.
- Pair live tabs by dragging onto the page, reopen the active pair on restart, and open shared companion windows with Ctrl+N.

- Frame notifications, tooltips and dialogs using the current theme. Keep keyboard focus while copying, offer Undo when archiving a tab and show persistent recovery guidance in the sidebar.
- Highlight the safe choice when confirming destructive actions or answering a site permission request.

- Hold Ctrl and press Tab to choose a recent tab in the current space. Release Ctrl to switch or press Escape to cancel.
- Drag sidebar tabs into order within the same section or folder without changing the selected page.

- Cancel queued sidebar actions when a routine SQLite save fails, including when the window closes before the failure notification arrives.
- Recheck space and profile identities when confirming a move or merge. Spaces with identical names can now be distinguished by their position in the list.
- Defer menu moves, confirmed merges and unloaded tab closes during a routine SQLite write. Keep the final checkpoint before publication.
- Exercise full-disk recovery and sudden guest power loss in an isolated ext4 virtual machine.

- Reopen sessions edited by 1.3.2 after SQLite rollback. Validate positional ownership before replacing orphaned tab, archive and history keys.

- Coalesce duplicate tab closes, respect before-unload refusal and cancel stale permission and document callbacks. Keep a stopped renderer’s tab available for reload.

- Preserve address drafts during space drags. Avoid resending committed collections and update only the affected SQLite rows for ordinary moves, closes and restores.

- Link spaces to stable profile keys across reorder, restart and JSON export. Validate open tabs, archived items and history against their owners while preserving existing account directories.
- Upgrade SQLite schemas 1 through 5 transactionally to schema 6. Store archived items and profile history in indexed rows and preserve their order on reverse export.
- Keep history clearing scoped to the confirmed profile. Retry unfinished SQLite cleanup across restarts and prevent stale JSON backups from restoring cleared visits or archived items.

- Report optional Linux memory pressure and swap page counters in `memory status --json`. The suspension policy is unchanged.

- Save space reorders and profile changes before replacing the live mapping. Preserve the current view when the save fails.
- Distinguish damaged ownership, backup-only sessions and missing SQLite files in doctor. Add an offline migration suite that runs without Swift or WebEngine.

- Added a [Cyberpunk skin and desktop visual refresh](docs/reviews/1.4-visual.md) with grouped menus, aligned shortcuts and matching site marks across the sidebar and command palette.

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
