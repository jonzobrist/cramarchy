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

### Interpreting doctor

A backup without a primary is reported as `missing_session` with `sessionCheck` set to `backup-only`. A damaged primary and an incompatible version return `invalid_session` and `unsupported_session` respectively. In these cases `backupValid` describes structure only. A valid backup can lack recent edits. Preserve the originals and check the reported `nextStep` before any recovery attempt.

An explicit list of space or profile keys must be complete, unique and nonempty. History accounts must refer to an existing profile. If ownership validation fails, doctor reports `invalid_ownership`. The browser blocks writes and automatic backup fallback, and migration refuses to activate SQLite. Legacy sessions without key arrays remain supported.

Run `cramarchy doctor --json` before recovery. The report excludes addresses, titles, profile names and absolute paths. The `storage` field identifies which format the marker selects. Check `ok` before trusting the selected copy. A leftover lock file can survive an interrupted process, so `locked` alone does not prove another writer is running.

| Finding | Safe next step |
| --- | --- |
| `invalid_marker` | Preserve the marker and the entire directory. Even a dangling marker link blocks JSON fallback. |
| `missing_database` or `invalid_database` | Close all regular windows. Preserve the original directory, including WAL, shared memory and journals. Check permissions and validate an independent copy offline. Retained JSON can expose cleared data or lose edits. |
| `unsupported_database` | Use a browser version that understands this newer schema. Leave the version number unchanged. |
| `incomplete_migration` | Without a marker the browser selects JSON. Preserve unmarked database files separately before comparing them with JSON. If JSON is missing, avoid launching until a copy has been verified. |
| `migrationDebris: true` with a JSON error | Address the JSON error as well as preserving leftover database files. A candidate may be empty or incomplete. |
| `cleanupPending: true` | The database passed validation but privacy cleanup remains outstanding. Release other readers and reopen normally to retry. Avoid restoring old JSON or backups. Check again after closing. |

### Testing recovery safely

`bin/test-storage` builds a temporary offline driver with process-exit checkpoints. The normal browser build excludes the fault controls. The recovery suite uses fresh temporary roots, pauses a synthetic writer with a pipe, and exits only its own driver subprocesses. A page limit on the candidate connection produces a verified `SQLITE_FULL` failure during migration without filling a filesystem. It checks the selected format in two fresh doctor processes after each interruption. The headless browser suite separately reopens a truncated database, checks private isolation, restores a verified test copy and reopens the session twice on each side of rollback. These checks exercise process failure. Full-volume and physical power-loss behavior still require dedicated disposable infrastructure.

## Files and recovery

- The application chooses `cramarchy` under XDG_DATA_HOME, falling back to `cra-omarchy` only when the new directory is absent. Quit all regular windows before switching. The CLI takes the same single-writer lock as the GUI.
- Migration reads `sidebar.json` or a valid backup after malformed input. An explicit unsupported version blocks both migration and fallback to an older session. It builds `browser.db.candidate`, checks a full logical round trip, renames the candidate to `browser.db`, then commits `storage.sqlite`. The original JSON files remain as sensitive recovery copies. Clearing history or the archive in SQLite mode removes those copies after a successful save.
- With a marker present, the database is authoritative. A failed database read disables saving. Never delete the marker to downgrade. Rollback checks both JSON destinations before writing, rejects links and non-regular files, and verifies the fresh primary and any existing backup against current edits before removing the marker and database. An older backup may still exist.
- If a candidate, unmarked database or leftover SQLite journal exists, a new migration refuses to overwrite it. Close the browser and copy the entire directory to a private backup before investigating. Preserve all database, shared memory and journal files together. Doctor reports `incomplete_migration` for unmarked leftovers unless a JSON error takes priority. An ordinary write failure removes the candidate and rollback journal created by that attempt. If the marker is absent the application reads JSON. If rollback reports failure after removing the marker, check doctor and preserve any residual database.
- Private windows skip persistent session storage. Regular data is unencrypted. SQLite secure deletion does not guarantee erasure from an SSD, filesystem snapshots or external backups.

## Implementation and limits

A dedicated thread owns one SQLite connection with synchronous FULL. Each tab has an integer key and a JSON payload. Separate sections hold metadata and open order. Archived items and history visits use indexed rows. Updating a title or visit time can write one tab and metadata. Membership and order changes still serialize the open list. A simple tab move updates the moved tab and any pending role edits after checking the original space key. A changed history still crosses the UI boundary as one array. Startup loads the complete logical snapshot.

The writer batches normal activity with a 300 ms debounce and a two-second deadline. A queued save can fail later. Failure invalidates incremental writes until a complete snapshot succeeds. An atomic flag limits the worker to one outstanding routine write. Further requests retain dirty state on the UI thread and retry on the timer. The two-second deadline cannot guarantee disk completion under load. [Tab and space operations](COMMANDS.md) that release views, as well as suspension, wait for a checkpoint before releasing the original content. A suspended page reloads from its address and restores eligible zoom and scroll state. JavaScript heaps and unsaved forms are outside this format.

Reordering spaces and changing a space’s profile checkpoint the complete change before updating the live mapping. Failed writes leave the original views and profile assignment intact. Changing profiles removes old suspension coordinates from affected tabs and archive entries.

### Space ownership and reverse export

Legacy JSON uses zero-based positions. For each space at position `i`, `profileIds[i]` selects a permanent engine slot in `profiles`. A missing entry or JSON null selects slot zero. Without a profile list only slot zero exists. Reject extra entries, fractions, negative values and out-of-range slots. Slot zero uses `left` and slot N uses `profile-N`. Moving or removing a space never renames a directory or renumbers an account.

New saves keep JSON version 1 and include `profileOwnership` version 1. Its `storageKeys` lists profile keys in slot order. Each pair in `links` binds a space key to a profile key, independent of pair order. Multiple spaces can share one profile. The browser resolves each key through this map and writes a complete numeric mirror for older readers. A missing, duplicate or conflicting link blocks loading and migration, even with a readable backup. Labels and origins never determine ownership.

SQLite schema 2 introduced the directory assignment in `profile_slots` and the ordered space keys in `space_profiles`, with a foreign key to the profile. Diagnosis reads development schemas 1 through 6 without upgrading them. Unknown versions block inspection, migration and reverse export. Explicit migration or the first successful live save upgrades it in one transaction, including the schema version. Missing legacy keys are generated once. Loading checks the rows against the saved positions and any explicit keys. New slots append to the existing list.

Reverse export preserves the original logical JSON for an untouched legacy migration, including omitted keys and null entries. After a browser save it includes the updated keys and numeric mirror. The headless suite exercises recovery from a truncated database using a verified copy. Physical power-loss and full-volume tests remain open.

After successful rollback, 1.3.2 can save a mixture of new positional records and older records carrying nested keys. Its writer drops the root ownership tables. When all five root ownership fields are absent, 1.4 ignores leftover nonempty string keys on tabs, archived items and visits only if the entire positional version 1 session validates. Import uses the current positions and account slots, since 1.3.2 may have moved those items. The next 1.4 save generates fresh keys. This compatibility step applies to JSON input and backups. It never repairs SQLite rows or overrides a declared mapping. Doctor and migration leave the source bytes intact.

### Open and archived items

A legacy item’s zero-based `space` selects an entry in the saved space order. IDs must be positive, below `nextId` and unique across both collections. Only an open item can be selected. New JSON saves set `tabOwnershipVersion` to 1 and add `spaceKey` to every item. The key must agree with the numeric mirror. The browser resolves the key before activating a view. Conflicts block automatic backup fallback, migration and normal writes to the damaged session.

SQLite schema 3 adds `item_spaces(id, archived, space_key)`. The ID is the primary key. A deferred foreign key to `space_profiles` allows a space merge and item reassignment to commit together. Loading checks every link against the collection, position and any explicit key in its payload. An extra or missing row blocks reverse export. A development database upgrade creates these links and advances the schema version in the same transaction. Offline upgrades reuse keys generated during schema 2 migration.

A move changes the destination key. Reordering spaces only changes positional mirrors. Merge and removal transfer affected items to the surviving destination. Closing and restoring change the collection while preserving identity. Incremental tab updates must match the existing open owner. Structural edits compare the supplied collections and write only changed links.

### Profile history and indexed archive

Legacy history entries use `account` as a slot, defaulting to zero only when absent. Schema 4 records the owning profile key for each history position in `history_profiles`. An index on profile key and position supports account checks. Schemas 4 and 5 keep visit payloads in section 3. New JSON saves set `historyOwnershipVersion` to 1 and include `profileKey` on every visit. The browser validates its numeric mirror and resolves the key before filtering history. Reassigning or merging spaces keeps visits with their original accounts, including profiles that currently have no space.

Schema 5 converts section 2 to `archived_tabs` in the same transaction as the ownership and version changes. Each row has the original item ID, a JSON payload and a unique positive rank. A deferred foreign key links the ID to `item_spaces`. Descending rank reproduces the saved order even when visit timestamps tie. Restore and expiry leave gaps. New items take higher ranks, so unrelated rows keep their old ranks. An arbitrary reorder or rank exhaustion rebuilds the ordering transactionally.

Rollback reads archived rows in rank order, validates IDs and space ownership, and reconstructs the JSON archive before removing the activation marker. A missing or conflicting row blocks export. For a clean SQLite archive, close and restore send only the new items, IDs to remove and expected previous count. The worker verifies the count and each removal before attaching the new owners. All changes commit together. A failed checkpoint invalidates the incremental path until a complete snapshot succeeds. Initial saves, dirty archives, space remaps affecting archived items and recovery still use complete arrays. When a merge omits the archive the worker independently verifies that all its stored space keys keep the same positions.

Schema 6 moves section 3 into `history_entries` with a foreign key to each ordered `history_profiles` position. Joining through `history_by_profile` returns one account’s visits in saved order. The same URL may occur under several profiles. Upgrading validates the old ownership links before removing the blob. A failed conversion rolls back the new tables, deleted section and schema version together. The browser keeps the existing 500-visit limit across profiles. The writer still receives the full changed history and can rewrite shifted positions.

### Journal policy

For a local SSD, live SQLite writes enable write-ahead logging (WAL) with synchronous FULL. Auto-checkpointing starts at 512 pages. The 2 MiB journal size limit applies after reset. Long-running readers can pin older pages and let the log grow. Clean shutdown attempts to truncate the log and return to a single file. Migration builds a standalone database. Offline rollback requires a successful checkpoint and a return to deletion journaling. A pinned reader can therefore cause rollback to fail. Close that reader and retry, leaving all files in place.

History clearing applies to the profile named by the confirmation target. Switching profiles before accepting cancels that action. Archive clearing applies across spaces. A failed checkpoint leaves the live collection unchanged. JSON privacy saves stage the replacement, discard the old fallback and skip rotating the pre-clear snapshot. SQLite reverse export refreshes any existing JSON backup from the verified export before deactivating the database.

A SQLite clear commits a `privacy_cleanup` record together with the deletion. The browser removes retained JSON copies and requests a WAL truncation. While an old reader holds the WAL or a file cannot be removed, the browser reports pending disk cleanup separately from a failed save. The cleared state remains authoritative. Cleanup retries every three seconds and on the next valid startup. Close other database connections before rollback. An existing reader can still see its old snapshot until it releases it. These safeguards cannot guarantee physical erasure from storage devices or backups.

Run `python3 tests/storage-benchmark.py` after building to compare journal modes on the build volume. In one 100-write test with a 1.6 MB unchanged archive, deletion journaling took 34.83 ms median and 77.22 ms p95. WAL took 8.10 ms median and 16.68 ms p95. Peak sidecar size sampled after commits was 453,040 bytes. A final WAL truncation took 8.52 ms. Retest before changing durability settings or deploying on another filesystem.

The storage suite limits the size of files in a child process, forces a spill before terminating a writer, pins a WAL snapshot across rollback and simulates stale sidecars. The browser suite covers a 150-edit burst, failed batch commits, protected sites, manual suspension and removal of a history marker from the live database and its journal. Those tests use artificial data. A terminated process does not reproduce loss of power to an SSD.

## Sidebar and command measurements

After building, run `CRAMARCHY_COMMAND_BENCH=1 bin/test-headless` on the target machine. The `queuedSidebarCommands` case uses 1,000 open and 10,000 archived synthetic records. It discards three warm-up cycles, then reports the median and p95 of 100 measurements per operation. The ordinary suite uses three measured command cycles and retains the correctness checks. A separate drag test holds a SQLite writer lock while changing titles during pointer motion.

The timed sequence moves the final background tab into a second space, merges that trailing space back into the first and archives the tab. Existing archive positions remain unchanged by the merge. The test submits an asynchronous visit update immediately before each command. The worker may finish it before dispatch. Command timing includes the synchronous checkpoint and UI state publication. Next-swap timing waits for a fresh Qt animation cycle and frame swap on the headless output. It excludes physical display latency. Sidebar timing covers a visible title change before painting. Search timing covers a key event through the matching result model. See the [overnight log](reviews/overnight.md) for hardware, results and limits.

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

### Full-volume and virtual power-loss checks

Run `bin/test-power` on x86_64 Linux with rootless Podman. The command downloads Debian build dependencies into a throwaway container. It uses KVM when accessible and can fall back to software emulation. Only the offline driver contains the pause points. Each scenario boots an initramfs with a new 32 MiB ext4 image as its sole block device. The guest has no network device or shared host directory. Never run the guest init script directly.

The full-volume case writes bounded padding inside that image until ext4 reports ENOSPC, checks migration and rollback refusal and retries after freeing the padding. Other cases pause the driver at known boundaries, cut power to that QEMU child, and check the chosen format on two independent boots. A surviving SQLite session must reverse-export its latest edit and reopen as JSON. Interrupted privacy cleanup must retain its obligation and discard the stale backup before export. The simulation covers guest kernel and application loss. Device firmware, physical write caches and actual battery loss remain untested.
