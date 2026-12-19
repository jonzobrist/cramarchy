# Cramarchy 1.4 overnight engineering log

Friday, 18 December 2026, Pacific time. Start from 0fa1f22 plus the uncommitted Cyberpunk, desktop refresh and planning changes. Keep those changes intact. The existing Bubbles install is the tested visual build. Overnight work stays in the checkout and isolated staging. Keep JSON the default. See [the release gates](../../PLAN.md).

## ARM64 test setup

Bubbles has the matching source and prebuilt ARM64 Swift core under a temporary staging directory. The staged core/core.cmake uses the existing library because the original temporary Swift toolchain is gone. The source for the Swift library matches. If Swift inputs change, rebuild the core before claiming a test result. Thoth is x86_64 and its old build directory contains ARM64 binaries.

Run these checks in a disposable checkout on the ARM64 host. Use a single compiler job when memory is limited.

```sh
scripts/check-tree.sh && git diff --check
JOBS=1 bin/build
REPEAT=3 TEST_TIMEOUT=750 bin/test-headless
bin/test-headless --staged
```

Confirm fresh logs and test exit status. The isolated Sway tests use synthetic data. Keep all browser launches and migration tests away from live profiles. Do not post personal information in reports. Record test evidence for each change below.

## Results

### Baseline and first fixes

On 0fa1f22 plus the visual changes and the new test, all four ownershipRoundTrip cases passed on Bubbles. The Qt browser suite used 20 and 1,000 tabs crossed with 0 and 10,000 archived records. Both profiles saw the same origin. The comparison covered the left and profile-1 engine directories, space and profile keys, routes, tab order, selected tab, pin homes, folders, favorites, archived entries and history accounts. It detected a deliberate account swap, compared SQLite before and after space reorder, then checked a post-migration alias edit after rollback and two JSON restarts. The test excludes automatically updated visit times. The separate storage.py matrix still compares the full offline logical JSON.


### Space edits and diagnostics

Reorder and profile changes now checkpoint the proposed state before modifying live references or releasing views. The blocked-writer test holds BEGIN IMMEDIATE and verifies the session bytes, active view, profile count and space key remain unchanged after rejected edits. The first integrated ARM64 run passed all four suites with 33 browser cases and 3 transfer cases including setup and cleanup.

The offline driver in bin/test-storage compiles the production store and command sources with Qt Core, independent of Swift. The matrix passed on Thoth. New doctor tests compare all synthetic files byte for byte before and after diagnostic calls. Cases include a missing primary, invalid backup, incompatible version, malformed marker, absent or corrupted database and interrupted migration. Explicit conflicting identity lists and invalid history account references now block backup substitution. Existing legacy data without identity keys remains supported. CI is configured, with hosted execution still unverified.

At 00:18 Pacific the integrated ARM64 ownership and recovery pass was green. Bubbles recorded four passing CTest suites in 92.93 seconds in ownership-night.log, including all four ownership fixtures, 33 Qt browser passes and 3 transfer passes. The isolated run emitted headless graphics and font configuration warnings. The new CMake configuration rebuilt the full ARM64 targets using the unchanged local Swift library. The stage-night executable reported 1.4.0-dev and passed tests/storage.py again. No changes were made to the installed browser or real profiles.

Only A is complete. Next, implement authoritative durable relationships in B. Preserve legacy profile storage names and handle the proposed state passed to SessionWriter.checkpoint during simultaneous reorder, merge or new profile creation. The current validation checks key consistency and account bounds but cannot identify every valid-looking positional swap without persisted ownership references.

### 00:29 Pacific · optional system memory diagnostics

Thoth's offline build now reports Linux memory PSI for some and full stalls, with 10, 60 and 300 second percentage averages and cumulative microseconds. Swap activity reports cumulative pages in and out. Missing or malformed optional fields remain null, separate from zero. The CLI exports only fixed numeric fields and reads no tab or profile data. The [usage guide](../USAGE.md) covers units and calculating rates between samples. Adaptive suspension still uses its existing available-memory signal.

The parser suite caught a malformed numeric token during development. After correction, bin/test-storage passed both the memory and storage suites. A second Release build passed both tests. Five live command snapshots matched surrounding readings from /proc/pressure/memory and /proc/vmstat, with an empty disposable data root after every run. Source checks and git diff --check passed. The new test target is also registered in the full CMake test build.

This pass used only Thoth. ARM64 integration, per-process proportional memory, timed workload measurements and any policy tuning remain open. No live installation or changes on Bubbles.

## 00:57 Pacific · 1.4 B · Space profiles

SQLite schema 2 records permanent profile slots and keyed space ownership. JSON saves include a checked numeric mirror for older readers. See [the position map](../STORAGE.md#space-ownership-and-reverse-export). Doctor reads schema 1 without upgrading. Migration and live saves commit schema and data together. Failed relinks retain the active renderer. Untouched legacy exports preserve the original logical JSON.

Thoth x86_64 passed all five headless targets, including 34 browser cases and three sidebar cases. The four ownership fixtures cover 20 and 1,000 open tabs with 0 and 10,000 archived, same-origin accounts, reorder, reverse export and two JSON restarts. A shared-account case covers creation, merge, removal, SQLite restart and JSON restart with profile-1. Injected failures covered a partial relink and schema upgrade. The final bin/test-storage run passed both targets including the additional invalid UTF-8 key test. The upstream Swift suite passed 64 tests. Tree and whitespace checks passed. Headless Chromium logged fontconfig warnings, so this run gives no visual rendering evidence.

Bubbles was offline. No live install, real profiles or push. ARM64 validation remains open. B still needs keyed tab, archive and history ownership. Keep schema 2 readable during subsequent upgrades.

### Local fallback on Thoth

The ignored build/owner-tools directory contains a temporary signature-checked Swift 6.1.2 toolchain and local compatibility libraries. Use a separate source copy to avoid the existing ARM build directory. Refresh the copy before each run. Use a new staging directory if files have been deleted or renamed.

```sh
(
  set -eo pipefail
  export PATH="$PWD/build/owner-tools/sdk/usr/bin:$PATH"
  export LD_LIBRARY_PATH="$PWD/build/owner-tools/compat"
  mkdir -p build/owner-local
  git ls-files -z --cached --others --exclude-standard | tar --null -T - -cf - | tar xf - -C build/owner-local
  cd build/owner-local
  bin/build >owner-build.log 2>&1
  bin/test-headless >owner-check.log 2>&1
  grep -E 'Totals:|tests passed|FAIL!' owner-check.log | cut -c1-180
)
```

## 01:40 Pacific · 1.4 B · Open and archived tab ownership

Schema 3 adds a keyed item_spaces row for every open and archived ID. JSON exports carry checked spaceKey fields and numeric positions. See [ownership rules](../STORAGE.md#open-and-archived-items). Schema 1 and 2 upgrades run in the save transaction. The offline schema 2 path reuses generated keys even when the original metadata lacks them. A positional conflict, duplicate ID, archived selection or invalid profile mapping blocks fallback to a stale backup. Selection and space reorder preserve unchanged ownership rows.

Thoth x86_64 passed both bin/test-storage targets and all five bin/test-headless targets with the local fallback above. The final run passed 35 browser and three sidebar cases, with no failures or skips. The new browser case moved a tab across accounts, forced an archive-link insert failure, checked the original view and durable owner, retried, reordered under a trigger forbidding link deletion, restarted SQLite, merged spaces, restored, archived again, exported JSON and restarted twice. The existing four large ownership fixtures passed. Launcher exercised a first live save from schema 2 and a conflicting primary with a valid backup. Offline cases covered schema 1 and 2 upgrade failures, invalid links, missing or extra rows, wrong collections, changed numeric positions and exact legacy rollback. Tree and whitespace checks passed.

No live install, real profiles, remote changes or push. ARM64 remains unverified for this change. B stays open for history account keys. Archive payloads remain in section 2. An indexed archive migration should read schema 3, preserve item_spaces ownership and verify the numeric mirror on reverse export. Full-volume and power-loss recovery remain separate tests.

## 02:22 Pacific · 1.4 B · History ownership

Schema 4 binds each history position to a permanent profile key with a foreign key to profile_slots. New JSON adds historyOwnershipVersion 1 and a checked profileKey per visit. Omitted legacy account means slot zero. Visits survive the removal of their last space. Thoth passed both offline targets and all five headless targets, including 36 browser cases and three sidebar cases. Same-URL visits in two profiles survived reorder, forced clear failure, successful account-specific clear, merge, restart and JSON reverse export. Offline fixtures rejected swapped, missing and extra ownership links and unsupported versions, then verified rollback and retry of a failed schema 3 upgrade. This completes the B ownership scope on Thoth. ARM64 verification remains open.

## 02:26 Pacific · 1.4 C · Indexed archive

After the B tests passed, schema 5 moved section 2 into archived_tabs with an ID primary key, unique rank index and deferred foreign key to item_spaces. New items prepend above existing ranks. Restore and retention leave gaps. Read schemas 1 through 5, reject unsupported versions and keep the activation marker unchanged on failure. Preserve the keyed JSON projection and original legacy order. See [storage details](../STORAGE.md#profile-history-and-indexed-archive).

Final Thoth x86_64 run passed both bin/test-storage targets and all five bin/test-headless targets, including 37 browser and three sidebar cases with no failures or skips. Tree and whitespace checks passed. The schema 4 fixture aborted after the archive conversion, verified the old blob and version remained intact, retried, tested corrupt payload rejection and exported the exact input including tied timestamps and an unknown field. Existing recovery cases now exercise indexed storage, including an interrupted dirty-page spill. Launcher upgraded schema 2 during a live edit in its disposable profile.

The 10,000-item trace saw no archive mutations during selection. A history payload update or ownership insert would have aborted the command. Restoring a middle item deleted one row. Archiving 200 added 200 rows, evicted 199 and updated zero survivors. Restart, clear and JSON rollback preserved the expected state. One instrumented run measured 47 ms for restore and 41 ms for bulk archive through synchronous command return. The largest WAL file sampled at command boundaries was 366,712 bytes. The explicit truncate checkpoint took 63 microseconds. These are single local observations with test triggers, not frame timings, percentile estimates or continuous WAL monitoring.

C remains open for indexed history payloads. Preserve the schema 4 account links when moving section 3. Archive edits still serialize and compare the full list, and these commands exceed a 60 Hz frame budget. ARM64 and full-volume or power-loss validation remain outstanding. Local disposable tests only. No push, live install or real browser profiles.

## 03:11 Pacific · 1.4 C · Indexed history and privacy cleanup

Schema 6 moves history payloads out of section 3 and into history_entries, joined to ordered history_profiles through the existing profile index. The 500-visit fixture checks both account queries, unknown fields, exact reverse export and transaction rollback after a forced schema 5 upgrade failure. Library confirmations capture the section and profile key. A changed history target cancels the action. JSON clears stage the new primary and skip backup rotation. SQLite rollback refreshes an existing fallback from the verified export.

SQLite now commits a privacy_cleanup record with each clear. A blocked checkpoint or failed removal leaves a pending cleanup warning across ordinary saves and restarts. A three-second retry and a startup check finish cleanup. The first pinned-reader test exposed that an idle open connection can still block journal-mode changes after the read transaction ends. The final test closes the reader before reverse export. It verifies failed archive deletion, both clears with a pinned reader, restart, retry, rollback and two JSON launches. Other tests cover an unremovable backup, stale backup replacement, same-URL profile isolation, retention, duplicate visits and a profile switch during confirmation.

Thoth passed bin/test-storage (2/2) and the local bin/test-headless run (5/5, 40 browser cases and 3 sidebar cases, no failures or skips). Tree and whitespace checks passed. Archive instrumentation recorded 46 ms restore, 40 ms bulk archive, a maximum sampled WAL size of 341,992 bytes and 59 microseconds for the explicit truncate checkpoint. Selection did not trigger the archive trace or history write guards. These are command-boundary samples, not continuous peaks or frame measurements.

C implementation is complete on Thoth. History is still passed as a complete changed array and shifted positions can require multiple row updates. Continuous WAL and frame measurements, ARM64 verification, true full-volume and power-loss tests remain open. Old readers may retain their snapshot until release. No physical erasure guarantee. No live profiles, installs, pushes or remote changes.

## 03:59 Pacific · 1.4 D · Sidebar and queued commands

Bubbles was offline in Tailscale and SSH timed out. No new ARM64 measurements. Used the ignored local Thoth build above, Release on x86_64 Ryzen 7 9800X3D, Qt 6.12.1, Btrfs, desktop power with governor unrecorded, headless Sway/Pixman at 1440×900 and 60 Hz. To reproduce on ARM64, follow the staging notes above and run `CRAMARCHY_COMMAND_BENCH=1 bin/test-headless`. Do not substitute the older ARM64 storage timings for this command workload.

A failed drag reproducibly moved focus from the address field to spaceButton0. Space buttons now take keyboard focus through Tab and leave pointer drags out of the address editor. A locked-writer regression changes visible titles during a pointer drag, then checks the draft, focus, scroll offset, row structure, selection, renderer and retry. A second regression rejects unrelated tab writes, checks pending edits and aborts a move after relinking. Restoring a tab under a forced ownership deletion failure rolls back the archive row and selection.

The writer acknowledges the arrays that were just committed. Clean SQLite moves verify the previous space key and send only the moved tab and pending edits. Close and restore update affected IDs. A trailing merge can omit unaffected archive rows after the worker checks their positions. Membership changes still save the full open order. Dirty collections and failed writes retain the full snapshot path.

Warm synthetic runs with 1,000 open and 10,000 archived, three warm-ups and 100 samples. Each cell is median / p95 in ms. The baseline predates frame and search instrumentation. The final run includes a fresh Qt animation and swap cycle after each operation. The command timer stops before waiting for that cycle.

| Operation | Before | Final | Final through next swap |
| --- | ---: | ---: | ---: |
| Visible title | 0.066 / 0.082 | 0.044 / 0.078 | — |
| Key to matching local result | — | 2.19 / 4.12 | — |
| Move background tab | 6.31 / 6.50 | 2.19 / 3.72 | 7.80 / 8.03 |
| Merge trailing space | 58.51 / 62.17 | 9.41 / 10.97 | 15.91 / 15.99 |
| Archive background tab | 49.89 / 53.23 | 6.71 / 8.01 | 15.90 / 15.94 |
| Next synchronous save | 42.74 / 44.60 | 0.095 / 0.115 | — |

Visit submissions immediately before the commands took at most 0.067 ms at p95. The worker can finish before dispatch. These samples do not guarantee contention or measure physical presentation. The merge leaves archived positions intact. Cross-profile renderer replacement, archive-heavy remaps, sustained disk contention and ARM64 remain open. Final swap p95 stayed within one nominal 60 Hz frame here. Retained synchronous acknowledgement and rollback guarantees pending evidence on target hardware.

Final Thoth suite passed all five targets with 43 browser and three sidebar cases, zero failures or skips. Offline tests passed 2/2. Tree and whitespace checks passed. No push, install, remote staging or real profiles.

## 04:44 Pacific · 1.4 E · Host lifecycle

The production TabHost now checks view identity, tab ID, space key and account. A same-account move retains the renderer and invalidates old operations. Profile changes release it after a successful checkpoint. Close requests coalesce and complete once. The first loopback run exposed a retry race after declining before-unload. Refusal now waits for a renderer round trip before accepting a retry. Permission cancellation releases the pending request without leaving a denied geolocation request marked as active media. Document generations guard selection, Reader, region capture, file output and suspension callbacks. Peek promotion checks its original space and account. See [host lifecycle](../COMMANDS.md#host-lifecycle).

The deterministic fake factory drives duplicate and delayed replies, refusal, same-account moves, account changes, ID reuse, renderer loss, failed save, retry and permission cancellation against the real host. A loopback form tests refusal and acceptance with an actual user gesture. Hiding the location requester dismisses the prompt and the page observes denial on return. The test verifies the disposable Qt renderer’s executable, command line and ancestry, pins its process descriptor, terminates that renderer and reloads the same tab with a new renderer PID. Delayed replies after a move, profile switch and close/restore cannot change the replacement view or reopen Reader. The clipboard test also covers cancelled capture.

Thoth x86_64 Release, Qt 6.12.1, isolated headless Sway. All five targets passed, including 45 browser cases and three sidebar cases, no skips or failures. Five additional fresh runs of fakeHostLifecycle, loopbackLifecycle, pageRequests and spaceProfiles passed. No binding loop, TypeError or ReferenceError in the final suite. Existing headless GPU, fontconfig and profile deprecation warnings remain. Tree and whitespace checks passed.

E is complete for the current Qt host on Thoth. ARM64 execution, full application crash recovery, broader permission/device coverage and Chromium-owned tab integration remain open. The renderer-loss case requires Linux pidfd support and readable process metadata. No real profiles, deployment, push or remote changes.

## 05:26 Pacific · 1.4 F · Recovery and interruption

Thoth x86_64, Qt 6.12.1. The offline-only driver now simulates process loss after candidate creation, verification, rename, activation, primary export, backup export, marker removal and each of the two privacy-copy removals. Each case checks authority through two fresh doctor processes. A pipe holds a real migration lock while competing migrate and rollback calls fail. A connection-local page cap produced a confirmed SQLite `SQLITE_FULL` during candidate creation. The originals remained byte-identical, no partial files remained and retry succeeded. The offline suite passed 3/3 and the recovery target passed ten consecutive additional runs.

Invalid or dangling markers block retained JSON. The browser rejects linked databases, and reverse export checks both destinations before replacement and verifies any refreshed backup. Doctor distinguishes a newer schema, preserves JSON errors alongside migration debris and reports pending privacy cleanup without printing session data. Failed storage commands point to doctor. See [the recovery guide](../STORAGE.md#interpreting-doctor).

The headless test truncated a disposable active database after saving a new edit. Two normal browser constructions reported damage and refused saves. A private window remained isolated. After preserving the damaged file and restoring a verified copy, two SQLite and two post-rollback JSON openings showed the latest edit. No automatic restore from retained JSON was added.

Final staged Release run under isolated Sway passed 5/5 targets, including 47 browser cases and three sidebar cases with zero skips or failures. The browser binary contained none of the three offline fault-control environment names. Tree and whitespace checks passed.

F remains partial. Hardware power loss and genuine filesystem exhaustion need separate disposable infrastructure. The process exits, per-child file-size limit and SQLite page cap cover distinct software failures. No live filesystem was filled, machine interrupted, real profile accessed, install performed or changes pushed.

## 06:05 Pacific · Final integration and release decision

**Hold 1.4.0-dev for hardware testing.** Thoth started from `0fa1f22` plus the complete working tree, including untracked source and fixtures. The clean test archive generated with `git ls-files` and tar had SHA-256 `4e85f9df043104731c183b0c77793e98a653cf36f61c1c01a80a5442592634c5` before final documentation edits. The original ARM build directory and installed browser were left in place. No live install, push, real profile or remote staging change.

### Regression found and fixed

A separate build of tag `v1.3.2` (`6b6a4b3`) created a synthetic loopback session. The staged candidate migrated it and added a tab in SQLite. Rollback preserved the edit, but after 1.3.2 added another tab, 1.4 rejected the session with `invalid_ownership`. The older writer dropped every root ownership table while retaining keys inside older tabs and visits. A valid backup lacked the newest edit.

The browser, doctor and offline migration now recognize that legacy JSON shape. They discard leftover nested keys in memory only for a fully validated positional v1 session with no root ownership declarations. Tests cover mixed old and new rows, archives, multiple account slots, damaged primaries, backup import, invalid positions and partial ownership. The same staged rehearsal now passes through the final 1.4 JSON reopen with all four loopback tabs. No fallback was needed.

### Reproduction and evidence

- Thoth x86_64 Release, GCC 16.2.1, Qt 6.12.1, Swift 6.1.2 from the temporary SDK above. Fresh source extraction and `bin/build -DCMAKE_INSTALL_PREFIX=/usr` passed. `core/test-upstream.sh` passed all 64 tests in the selected Swift subset. `bin/test-storage` passed all three native targets.
- New `bin/test-headless --staged` passed with and without `CRAMARCHY_132_BINARY` pointing at the separate staged executable. The wrapper used a temporary DESTDIR and isolated Sway, XDG roots and session bus. Desktop validation, launcher arguments, icon, licenses, docs, version, relative RUNPATH, actual bundled core resolution with loader overrides unset, storage and launcher checks passed.
- Standalone Chromium 159.0.8154.58 passed `python3 tests/chromium-control.py` in a disposable profile, including query, create, select, close and re-query. Qt still reports that `chrome.tabs.query` is unavailable. This remains an engine compatibility gap.
- Final `REPEAT=3 bin/test-headless` passed all five targets three times in 154.83 seconds. Each round passed 47 browser and three sidebar cases with zero skips. No QML binding loops, ReferenceErrors or TypeErrors appeared. Headless logs included EGL/Chromium graphics context failures, Fontconfig configuration errors and WebEngineProfile deprecation warnings. Verify rendering and profile behavior on a real desktop before sign-off. An earlier wrapper run was invalidated when the test wrapper in the scratch copy changed while running. The reported run used a fresh, unchanged extraction.
- Bubbles was offline and SSH timed out. On Thoth, rootless Podman with QEMU 11.1.3 ran a Debian trixie ARM64 userspace with GCC 14.2, Qt Core 6.8.2 and SQLite 3.46.1. Copied the matching CMakeLists.txt, bin, src and tests from a read-only mount into temporary container storage. `bin/test-storage` passed 3/3 on the fixed candidate in 58.91 seconds, covering memory measurements, fault recovery and storage including downgrade reimport. The earlier pre-fix ARM run also passed its smaller matrix. The emulator timings are test durations only. No ARM64 browser, compositor, power or latency results are inferred.
- `scripts/check-tree.sh` and `git diff --check` passed. Local ignored evidence under `build/morning.Ro0trc/` includes `final.tar`, `final-build.log`, `final-headless.log`, `final-stage.log`, `final-upgrade.log`, `final-storage.log`, `final-arm.log`, `swift.log` and `control.log`.

### Remaining gates at 06:13 Pacific

D still needs native ARM64 interaction measurements. F still needs a dedicated disposable full volume and controlled power-loss testing. G needs a clean native ARM64 build, three isolated browser rounds, staging and the cross-version rehearsal on target hardware. Verify launcher integration, light and dark themes, narrow windows, translations, RTL layout, scaling, downloads, GPU rendering and recovery on the real desktop with synthetic profiles. Packaging and publication remain deferred. JSON stays the default.

## 11:40 Pacific · Native ARM64 follow-up on Bubbles

Apple M2 MacBook Air, 15 GiB usable RAM, AC power, performance governor, Btrfs, Qt 6.12.1, Release, isolated Sway at 60 Hz. Built in a fresh disposable directory with one low-priority compiler job. The ARM64 Swift core was reused after comparing checksums of the core and vendor sources with Thoth. Only the staged CMake adapter differed. This is a native C++ and QML rebuild with an existing Swift binary. No live installation or user session data was used.

The desktop was under severe memory pressure before testing. Available memory fell to 1 MiB during the initial full run. Stopped that test scope and switched to bounded, targeted runs. The native memory test passed. A lightweight CLI linked against the ARM64 build's production browser-core archive passed the storage matrix, including rollback after a 1.3.2 edit. The temporary install passed desktop-file validation and resolved its own core via relative RUNPATH.

### Sidebar and command measurements

Search now skips building the open URL set when history cannot contribute results. A merge retains objects in earlier, unaffected spaces. New assertions cover object identity and history deduplication. Thoth passed all five targets, including 47 browser and three transfer cases. Bubbles relinked the updated QML with its existing test object and passed the import, large sidebar and invalid-marker cases. The new assertions ran on Thoth. Use `CRAMARCHY_COMMAND_BENCH=1 bin/test-headless --browser queuedSidebarCommands` for the focused measurement.

One thousand open tabs, ten thousand archived items, 100 measured samples after three warmups. Values are median / p95 in milliseconds. Each command follows a queued visit update. Completion of that update can precede dispatch. The next swap includes the command itself.

| Operation | Thoth | Bubbles | Bubbles through next swap |
| --- | ---: | ---: | ---: |
| Visible title | 0.041 / 0.095 | 0.015 / 0.028 | — |
| Key to local results | 0.92 / 2.71 | 0.92 / 5.45 | — |
| Move | 2.13 / 3.50 | 20.11 / 34.56 | 26.15 / 40.06 |
| Merge | 8.36 / 8.79 | 31.10 / 40.69 | 36.11 / 47.65 |
| Archive | 6.69 / 8.05 | 26.39 / 43.19 | 31.83 / 50.92 |
| Follow-up save | 0.091 / 0.111 | 0.203 / 0.364 | — |

The ARM64 run used nice 8 and a 550 MiB test scope limit. These are stressed observations. Repeat on a quiet machine before attributing differences to the CPU or storage. Search and title updates met the proposed budgets. Destructive commands exceeded a 16.7 ms frame. D remains open for asynchronous acknowledgement with target revalidation, save failure and stale callback tests.

### Follow-up after memory pressure eased

The first broader attempt was stopped after 27 passing Qt entries when system-wide memory stalls rose sharply. Once Bubbles had roughly 4 GiB available, recompiled the full test binary with the new assertions. All three native offline targets passed in 14.82 s, including fault injection. The separate Thoth suite passed all five targets with 51 browser and three transfer cases.

The first ARM64 staged upgrade rehearsal timed out waiting for the SQLite edit. The test had shut down its loopback server before the optional cross-version steps. Moved shutdown after those steps and required HTTP hits as well as saved state for each launch. The corrected rehearsal passed on Thoth and Bubbles with separately staged builds of tag `v1.3.2`. Both versions preserved edits through migration, rollback, a legacy save and the final JSON reopen. Bubbles used the same verified Swift core for both builds. The regular installation on Bubbles reported `1.4.0-dev` before testing and was left unchanged.

The [asynchronous move prototype](../COMMANDS.md#asynchronous-move-experiment) uses a real SQLite store and simulated target views. It exercises success, source mismatch, replacement and failure after replacement. Production publication still waits for the synchronous checkpoint. Outstanding work includes serializing competing mutations, shutdown and reconciling an already committed result with a changed view.

### 11:54 Pacific · Bubbles results

The integrated native ARM64 `REPEAT=3 bin/test-headless` run passed all five targets three times in 267.46 seconds. Each round recorded 51 browser and three transfer passes with zero skips, including the four prototype scenarios. No binding loops, TypeErrors, ReferenceErrors or fatal Qt errors were logged. The normal launcher rounds do not use the optional legacy binary. The corrected staged launcher check separately exercised the full cross-version path. The Qt extension control still reported unavailable `chrome.tabs.query`.

Repeated the focused 100-sample command benchmark with the same test scope settings and 4,610 MiB available at launch. Median / p95 in milliseconds for title updates was 0.037 / 0.075, search 0.90 / 4.52, move 18.57 / 26.10, merge 30.00 / 36.54, archive 25.56 / 30.76 and follow-up save 0.194 / 0.286. Through the next swap the respective move, merge and archive p95 values were 32.94, 42.25 and 37.05 ms. The command delays persist with more free memory. Do not attribute the entire cost to memory pressure.

Evidence copied to Thoth under ignored `build/bubbles.ziX31x/` includes full.log, commands.log, recheck.log, offline.log and stage-retest.log. Keep the release on hold for an independent ARM64 Swift rebuild, real desktop rendering and integration checks, asynchronous command integration and dedicated full-volume and power-loss tests. No push or live install.
