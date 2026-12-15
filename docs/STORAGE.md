# Cramarchy 1.4 development storage

JSON remains the default. SQLite is an opt-in experiment. Keep the installed 1.3.2 launcher away from any migrated profile. It cannot recognize the SQLite marker and may write a divergent JSON session. Use a disposable profile for evaluation.

## Run the development build in isolation

From the repository root, run the following in a terminal on Wayland. The subshell keeps the temporary data paths and the separate session bus local to this test. Open a few sample links and quit with Ctrl+Q each time. The second window uses SQLite. Changes in that window should be present in the third window after rollback.

```sh
(
  set -eu
  root=$(mktemp -d)
  echo "Test directory $root"
  export XDG_DATA_HOME="$root/data" XDG_CACHE_HOME="$root/cache" XDG_CONFIG_HOME="$root/config"
  export QT_QPA_PLATFORM=wayland
  build/cramarchy --version
  build/cramarchy memory status --json
  dbus-run-session -- build/cramarchy
  build/cramarchy doctor --json
  build/cramarchy storage migrate --json
  build/cramarchy doctor --json
  dbus-run-session -- build/cramarchy
  build/cramarchy storage rollback --json
  dbus-run-session -- build/cramarchy
)
```

The printed directory remains on disk and can contain browsing data. Use synthetic links. For unattended tests run `bin/test-headless`. The CLI accepts the four commands above without a display. Reports use schema version 1. Memory statistics describe the whole system. Doctor checks the selected session, reports the lock file and omits URLs and profile names. Its SQLite check opens the database read-only, checks the schema and runs SQLite quick_check before reconstructing the session. It cannot diagnose cookies, extensions or rendering problems.

## Files and recovery

- The application chooses `cramarchy` under XDG_DATA_HOME, falling back to `cra-omarchy` only when the new directory is absent. Quit all regular windows before switching. The CLI takes the same single-writer lock as the GUI.
- Migration reads `sidebar.json` or a valid backup after malformed input. An explicit unsupported version blocks both migration and fallback to an older session. It builds `browser.db.candidate`, checks a full logical round trip, renames the candidate to `browser.db`, then commits `storage.sqlite`. The original JSON files remain as sensitive recovery copies. Clearing history or the archive in SQLite mode removes those copies after a successful save.
- With a marker present, the database is authoritative. A failed database read disables saving. Never delete the marker to downgrade. Rollback writes and verifies a fresh JSON snapshot containing current edits before removing the marker and database. An older backup may still exist.
- If a candidate, unmarked database or leftover SQLite journal exists, a new migration refuses to overwrite it. Close the browser and copy the entire directory to a private backup before investigating. Preserve all database, shared memory and journal files together. Doctor reports `incomplete_migration` for unmarked leftovers. An ordinary write failure removes the candidate and rollback journal created by that attempt. If the marker is absent the application reads JSON. If rollback reports failure after removing the marker, check doctor and preserve any residual database.
- Private windows skip persistent session storage. Regular data is unencrypted. SQLite secure deletion does not guarantee erasure from an SSD, filesystem snapshots or external backups.

## Implementation and limits

A dedicated thread owns one SQLite connection with synchronous FULL. Each tab has an integer key and a JSON payload. Separate records hold metadata, order, history and the archive. Updating a title or visit time can write one tab and metadata. Structural edits still serialize the open list. Changing history or the archive serializes that collection. Startup loads the complete logical snapshot.

The writer batches normal activity with a 300 ms debounce and a two-second deadline. A queued save can fail later. Failure invalidates incremental writes until a complete snapshot succeeds. An atomic flag limits the worker to one outstanding routine write. Further requests retain dirty state on the UI thread and retry on the timer. The two-second deadline cannot guarantee disk completion under load. [Tab and space operations](COMMANDS.md) that release views, as well as suspension, wait for a checkpoint before releasing the original content. A suspended page reloads from its address and restores eligible zoom and scroll state. JavaScript heaps and unsaved forms are outside this format.

The schema is transitional. Space and profile keys survive reorder and restart, while several relationships still use legacy positions. Engine storage directories stay in place. Outstanding work includes normalized ownership, true power-loss and full-volume tests, and recovery from a damaged live database.

### Journal policy

For a local SSD, live SQLite writes enable write-ahead logging (WAL) with synchronous FULL. Auto-checkpointing starts at 512 pages. The 2 MiB journal size limit applies after reset. Long-running readers can pin older pages and let the log grow. Clean shutdown attempts to truncate the log and return to a single file. Migration builds a standalone database. Offline rollback requires a successful checkpoint and a return to deletion journaling. A pinned reader can therefore cause rollback to fail. Close that reader and retry, leaving all files in place.

Clearing history or the archive synchronously checkpoints the changed data, requests WAL truncation and removes the retained JSON files. If another reader prevents truncation, the UI reports a save failure. Close other readers and repeat the clear action. Do not rely on this for physical erasure.

Run `python3 tests/storage-benchmark.py` after building to compare journal modes on the build volume. In one 100-write test with a 1.6 MB unchanged archive, deletion journaling took 34.83 ms median and 77.22 ms p95. WAL took 8.10 ms median and 16.68 ms p95. Peak sidecar size sampled after commits was 453,040 bytes. A final WAL truncation took 8.52 ms. Retest before changing durability settings or deploying on another filesystem.

The storage suite limits the size of files in a child process, forces a spill before terminating a writer, pins a WAL snapshot across rollback and simulates stale sidecars. The browser suite covers a 150-edit burst, failed batch commits, protected sites, manual suspension and removal of a history marker from the live database and its journal. Those tests use artificial data. A terminated process does not reproduce loss of power to an SSD.

## Local measurements

One ARM64 Release run with WAL under headless Sway, with the temporary test directory on Btrfs. Each cell reports milliseconds at p95 over 100 calls after three warmups. Each queue sample waits for the previous worker job outside the timer so that coalescing cannot produce misleadingly low times. The open tabs are synthetic model records. Only selected content needs a view. Run `bin/test-headless` and inspect the `sqliteResponsiveness` BENCH lines for median and p95.

| Open | Archived | Queue visit update | Wait for commit | Relabel sidebar row |
| ---: | ---: | ---: | ---: | ---: |
| 20 | 0 | 0.208 | 13.138 | 0.131 |
| 1,000 | 0 | 0.249 | 13.232 | 0.563 |
| 20 | 10,000 | 0.329 | 12.547 | 0.198 |
| 1,000 | 10,000 | 0.380 | 17.997 | 0.115 |

Queue time ends at submission. Commit time includes the worker round trip. Relabel measures QML role updates before painting. The test checks that the sidebar model had no structural changes and reads the final state back from disk. These numbers exclude network activity, startup, frame presentation and mass archival. The [historical experiment](reviews/1.3-architecture.md) used a different save path and sample size.

The earlier development baseline showed sub-millisecond commits that did not reproduce in this session. With the same 1,000/10,000 fixture and deletion journaling in this session, synchronous commit p95 was 40.00 ms. Use the current measurements for planning. A synchronous checkpoint can still block a frame.
