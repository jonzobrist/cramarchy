# Local browser commands

Window actions run in [TabCommands.qml](../src/application/TabCommands.qml). The Qt UI is the only caller. Pages, extensions and D-Bus clients cannot submit arbitrary actions. The separate headless [process commands](../src/application/commands.cpp) handle diagnostics and offline storage.

Call `tabCommands.dispatch(name, args, token)` from the window context. Omit the token for an ordinary click. A result includes `ok` and, for known commands, the name, UI source, capability and recovery action. A failed action includes an error code. Recovery actions describe what a user can do. There is no general undo stack.

| Command | Arguments | Result and recovery |
| --- | --- | --- |
| `tab.open` | HTTP(S) URL or `about:blank` in `url` | Returns the new tab ID. Close it to reverse. |
| `tab.select` | Numeric `id` | Focuses a current tab, waking its view if necessary. |
| `space.switch` | `spaceKey` | Selects the most recently visited tab or opens a blank one. |
| `tab.move` | `id`, `spaceKey` | Returns `previousSpaceKey`. Move back to reverse. Crossing profiles releases the original page. |
| `tab.archive` | `id` | Only for an unpinned tab after the UI has negotiated close. Blank pages have no archive entry. |
| `tab.restore` | Archived `id` | Reopens the archived URL. It cannot restore unsaved form state. |
| `today.archive` | `keepId` or -1 | Archives unpinned tabs in the current space, optionally keeping one. Restore individually within archive limits. |
| `space.merge`, `space.remove` | `sourceKey`, destination `spaceKey` | Merge moves tabs. Remove archives nonblank tabs. Neither recreates old space settings on undo. |
| `tab.suspend` | Optional `id` | Adaptive mode only. Success means the page checks started. Observe the task manager for the final count. Select the tab to reload. |

A space key remains stable across reordering. The controller resolves it to the current position when executing. A missing target fails before mutation. Organization changes require a usable session or a private window. Private windows apply changes only in memory and cannot request persistent suspension.

The last 128 successful tokenized requests per window are kept in memory. Retrying the same token with the same serialized arguments returns the cached result. Different arguments produce `request_conflict`. Failed operations can be retried. This provides no deduplication across restarts, windows or eviction.

For archive, restore, move, merge and removal, compute the resulting collections and selection before writing. The synchronous checkpoint waits for any older background update. A failed transaction leaves the current view and prior selection intact. After success, the controller releases affected views and applies the new state. The storage contract and remaining recovery limits are in [STORAGE.md](STORAGE.md).
