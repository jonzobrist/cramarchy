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

SQLite uses a smaller write for moves that preserve tab membership and order. It checks the source space key in the transaction and saves pending title changes along with the moved tab. Moving the last tab out of the active space creates a replacement blank tab and writes the complete open order. A failed move preserves the original selection, view and address draft. Space buttons accept keyboard focus through Tab without taking focus when a pointer drag starts.

## Host lifecycle

The regular tab host checks the current view object, tab ID, space key and profile slot before accepting callbacks. A reorder keeps the same space key. Moving within an account preserves the renderer and invalidates pending work. Moving across accounts releases the old view only after the session checkpoint succeeds. Peek promotion resolves the original space key and requires the original account.

A user close request starts one negotiation per view. Repeated requests coalesce while WebEngine resolves the page’s before-unload handler. Refusal leaves the page open. A renderer round trip finishes the refusal before a retry. An accepted request rechecks ownership and generation before invoking the archive command. The host emits one completion for the negotiation, including cancellation, renderer exit or checkpoint failure. An abnormal renderer exit leaves the tab available for reload or close.

Navigation, a hidden or released view, a space move and renderer termination invalidate outstanding document work. Selection, Reader, capture and suspension replies check the issuing document generation before acting. Pending permissions are cancelled when their view goes away. Cancelling a permission does not mark the page as actively capturing media.

The `fakeHostLifecycle` test drives the production host with [a controlled page factory](../tests/FakeHost.qml). The `loopbackLifecycle` case uses a local HTTP server and an isolated WebEngine profile. It simulates process loss only after checking the renderer command line, executable and ancestry under the test process, using a Linux process file descriptor. Neither test needs an installed browser profile.

## Asynchronous move experiment

Run `bin/test-headless --browser asynchronousMove` for the test-only prototype. A routine edit enters the SQLite queue first. The experiment holds a second task behind a gate until the UI has processed an event, then waits off the UI thread for the move transaction. A successful reply updates a simulated view only if the captured view still owns the target. A replaced view requests reconciliation. A source-key mismatch leaves the move unapplied and retains the earlier edit. Reverse export checks what actually committed in all four cases.

Production commands still wait for durable acknowledgement. The prototype uses a simulated view and a joinable task. Before wiring this into the browser, serialize conflicting edits, guard view lifetime and generation, reconcile committed state after replacement, and test shutdown during a pending command. The gate demonstrates event ordering and does not measure frame latency.

### Waiting for routine writes

Menu moves, the merge dialog and close requests for unloaded tabs can wait for a routine SQLite save. The window queues intentions and resumes them on the worker's completion signal. A failed save invalidates the writer and prevents pending actions from publishing. Closing the window drains outstanding requests before the final save. Loaded pages retain their existing close negotiation.

Move confirmations retain the original tab object, address, page and account mapping. A replaced tab or changed profile cancels the operation. The merge dialog snapshots the source and candidate keys so duplicate labels cannot redirect a merge. The final transaction still blocks publication until the worker confirms success. The asynchronous final acknowledgement experiment remains test-only.

The session keeps the write pending until the UI receives the worker result. A synchronous checkpoint or window close waits for that result if necessary. A failure cancels queued commands and marks all collections dirty before the next save. This lets shutdown retry the edits without applying a move that depended on the failed write. The later queued notification cannot report the same failure twice.

Run `bin/test-headless --browser queuedConfirmation failedQueuedMove` to exercise this ordering. The failure test rejects a tab write with a temporary SQLite trigger, waits for the worker without pumping UI events, then drops the trigger. The database can accept a move at that point. Both ordinary event delivery and immediate shutdown must preserve the edit in the original space after rollback and reopen.
