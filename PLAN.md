# Cramarchy product and engineering plan

**Launcher baseline** — 1.3.2 on Omarchy aarch64, 15 December 2026. This plan uses release numbers to establish order. Dates and performance thresholds are provisional. Work is complete only where an implementation and evidence are recorded.

## Product promise

Open a laptop, resume a space, follow links in the intended account and get back to work without managing RAM. Keep Arc’s spatial organization and Cra’s keyboard workflows. Make the browser feel native on Omarchy. A person should be able to inspect a problem, understand a suggested fix, apply it and undo it. A configured agent may help at any of those steps. Core browsing, diagnosis and recovery must work offline without an AI account.

The first hardware target is a 16 GiB Apple Silicon laptop running Omarchy with Wayland and SSD storage. Treat other Linux desktops and architectures as support candidates after the primary target passes. Keep the browser usable without Omarchy commands, a running agent or access to cloud services.

## Where we start

- [x] Independent CMake project with its own icon, application identity and launcher. Selected Swift files, tests, license and fixtures are pinned in [third_party/cra](third_party/cra/REVISION).
- [x] Spaces, profiles, pins, folders, Peek, Little Windows, split view, scoped site search, Boosts and sidebar transfers. See the [user guide](docs/USAGE.md) for details and limitations.
- [x] Opt-in adaptive suspension. A suspended page reloads. The session stores address, account reference, zoom and position. Unsaved web application state can be lost.
- [x] Local Swift, Qt and portal suites and a Chromium extension control. The control exposes a missing tabs API in the current Qt host. See [engine findings](docs/ENGINE-COMPATIBILITY.md).
- [ ] Demonstrate equivalent behavior against running Mac references. The [desktop inventory](docs/features.html) tracks 267 workflows, separately from 157 Cra commands, 267 settings and 99 mobile comparisons. The 1.3.1 desktop snapshot has 63 locally verified, 37 implemented, 43 partial, 111 missing and 13 unverified. Local verification alone cannot establish parity.
- [x] Resolve the known Omarchy private flag and help probe mismatch before promoting Cramarchy as the system default. Public release and Omarchy package acceptance remain separate decisions.

## Decision order

| Milestone | Outcome users should notice | Gate before advancing |
| --- | --- | --- |
| 1.3.x | Reliable launches and predictable recovery | Clean ARM64 build, isolated tests, safe private routing and version checks |
| 1.4 | Responsive sidebar and durable state | Transactional migration, reversible upgrades, bounded UI work |
| 1.5 | Native Omarchy behavior and self-diagnosis | A person and an agent can reproduce the same safe commands |
| 1.6 | User-directed repairs and AI assistance | Preview, consent, cancellation, local fallback and redaction tests |
| 1.7 | Smooth switching under memory pressure | Bounded memory, measured wake times and private-data checks |
| 2.0 | Browser-host compatibility decision | Working extension, isolation, input, update and rollback proofs |

Start the engine feasibility work alongside 1.4. Start memory measurements with the first change. Neither requires waiting for the corresponding release. If the engine candidate fails its gates, keep shipping the Qt build and publish the differences.

## Architecture and dependencies

| Owner | Responsibilities | Constraints |
| --- | --- | --- |
| Qt Quick / QML | Window layout, keyboard handling, accessibility, visual state | No database writes or cross-profile decisions inside delegates |
| C++ application controller | Typed commands, validation, event ordering, undo and state ownership | One mutation path shared by menus, shortcuts, CLI and agent actions |
| Sidebar model | Stable IDs, ordered trees, visible rows, selection and scoped search | Incremental notifications. Stable identities survive reorders and merges |
| Browser adapter | Pages, windows, permissions, downloads, focus and lifecycle events | Engine handles stay inside the adapter. Tag callbacks with profile, tab and generation |
| Resource manager | Memory pressure, idle policy, eligibility, wake and retention | Protect work first. Never kill arbitrary renderer processes |
| Storage worker | SQLite transactions, migration, backup, checkpoints and recovery | One ordered writer. No QML object crosses threads |
| Portable CraCore | Behavior shared with upstream through the C bridge | Pin and test each imported policy. Keep Linux modifications outside vendored code |
| Desktop integration | XDG, portals, session bus, themes, language and optional Omarchy commands | Missing integration degrades to ordinary Linux defaults |

Keep C++17, Qt Quick, CMake, Swift and the current Qt WebEngine adapter for the next milestone. Introduce SQLite behind the storage interface. Retain libxml2 for bookmark interchange. Use existing Qt and Linux facilities before adding a daemon, Rust runtime boundary or compression dependency. A new dependency needs a measured benefit, ARM64 build proof, owner, license review and update path.

Create src/application, src/storage, src/sidebar, src/browser, src/engine, src/memory and src/ui as code moves. Keep each move reviewable. Preserve the current application ID, data roots, desktop file and D-Bus routing during extraction. Avoid a simultaneous language, engine and persistence rewrite.

## 1.3.x · protect the baseline

1. Publish the independent source tag and verify a fresh export on ARM64. Record the tested toolchain and the installed library resolution. Keep release archives free of profiles, caches, toolchains and local absolute paths.
2. Parse help, version and launch flags before constructing the GUI. Map private aliases used by the Omarchy launcher to one private mode. Reject unknown options explicitly. A private request must never forward its URLs to the regular process. Test simultaneous launches, no D-Bus, already-running windows, multiple links and invalid schemes.
3. Reproduce the existing extension probe on each system WebEngine update. A green test for running the popup does not imply the tabs API works. Keep extension support labeled partial until the expected results are asserted.
4. Run the same smoke test with the original cra-omarchy data root, the current data root, both present, read-only storage and a corrupted primary file. Use synthetic data throughout.

**Exit evidence** — A clean checkout builds, the installed launcher reports the same version as the source tag, a private launch leaves no regular history, and startup never silently replaces an unreadable session. Hold default-browser promotion until the launcher cases pass.

## 1.4 · application architecture and durable state

### Implementation status · 1.4.0-dev

| Area | Working now | Next gate |
| --- | --- | --- |
| Launcher and recovery | 1.3.2 handles private aliases, handoff, invalid arguments, read-only and damaged files | Keep the isolated process tests green on each package build |
| Commands | [Local command registry](docs/COMMANDS.md) for tabs, spaces and suspension. Offline commands for storage and diagnostics | Add explicit consent for external callers, a general undo stack and replay protection beyond a single window |
| Sidebar | ID lookup, row updates, keyed tab and archive ownership | Test drag, focus and scrolling under churn |
| Engine | Qt lifecycle guards, close negotiation, permission cancellation and renderer reload | ARM64 lifecycle tests, broader permissions and a proof with Chromium-owned tabs |
| Storage | Optional WAL worker, indexed profile history and archive rows, migration and rollback. File size limits, interrupted writes and pinned-reader tests | Normalize remaining sections, run real full-volume and power-loss tests, verify backup recovery |
| Performance | One outstanding asynchronous save, burst test and [100-sample storage measurements](docs/STORAGE.md) | Measure frame times, larger checkpoint stalls and real workloads at low memory |

Keep JSON as the default and retain the 1.3.2 rollback build during this phase. Never launch an older binary against a migrated profile. Run the reverse export first.

### Review and completion sequence · 17 December 2026

Reviewed `0fa1f22`, two commits after `v1.3.2`. The [window commands](docs/COMMANDS.md), Qt host and asynchronous writer already exist. Three gaps determine the order of work.

- **Account identity comes first.** SQLite schema 6 binds open and archived IDs to space keys and history to permanent profile slots. It checks the [legacy position map](docs/STORAGE.md#space-ownership-and-reverse-export). The [database](src/storage/store.cpp) stores archive and history payloads individually. Changed collections still cross the UI boundary as complete arrays. A successful integrity check can miss a valid tab pointing at the wrong account. Compare logical ownership across both formats before changing storage.
- **Measure blocking work separately.** The [largest fixture](docs/STORAGE.md) queued a visit update in 0.380 ms at p95, while waiting for commit took 17.997 ms. Destructive commands can wait for a previous save too. Measure the actual command through visible completion before deciding whether to move that wait off the UI thread.
- **Make recovery a release decision.** The old launcher ignores the SQLite marker. Keeping JSON as the default still leaves opt-in users exposed during downgrade. Prove a safe return path before shipping migration to users.

Each row is a reviewable change or test report. Check it off only with a tested revision and linked evidence. Dependencies refer to rows in this table.

| Done | Step and dependency | Deliverable and acceptance test |
| --- | --- | --- |
| [x] | A · Baseline · [ARM64 results](docs/reviews/overnight.md) | Add a shared synthetic fixture and logical comparison helper to the storage and browser suites. Use two accounts with the same URL, distinct storage directories, reordered spaces, pins, folders, routes, selection and archived tabs. Capture JSON → SQLite → edited JSON → restart for 20 and 1,000 tabs crossed with 0 and 10,000 archived items. Prove the comparison rejects a swapped account even when counts match. |
| [x] | B · Ownership after A · [Thoth results](docs/reviews/overnight.md) | Document the legacy position-to-key map and version the schema. Read legacy JSON and existing development databases. Convert references in one transaction, enforce ownership and preserve engine directory names. Test reorder, merge, removal, restart and reverse export. Reject ambiguous or dangling references without touching the source. |
| [x] | C · Indexed collections after B · [Thoth results and sampled WAL peak](docs/reviews/overnight.md) | Move archive and profile history into indexed rows in separate changes. Compare order, retention, restore and clear against A. Trace writes to prove selection leaves both collections untouched. Record single restore and bulk archive latency, peak WAL size and checkpoint time. |
| [x] | D · Sidebar and commands after B · [Native timings, failure tests and prototype at 1f5fa49](docs/reviews/release-1.4.md) | Test drag, focus, scrolling and selection under concurrent title changes and failed moves. Measure the UI budgets below and end-to-end move, merge and archive with a queued save. If waits drop frames, prototype asynchronous acknowledgement and recheck target identity before release. Failure must preserve the original view. |
| [x] | E · Host lifecycle after A · [Thoth and Bubbles fake and loopback results](docs/reviews/overnight.md) | Add a fake host and loopback tests for close refusal, renderer exit, cancelled permissions and delayed callbacks after move, profile change or close. Verify exactly one completion and no stale mutation or cross-account view. |
| [ ] | F · Recovery after C–E · [Full ext4 guest and virtual power cuts passed, physical rig pending](docs/reviews/release-1.4.md) | Inject interruption around candidate creation, rename, marker changes, rollback and backup cleanup. Repeat on a disposable full volume and a controlled power-loss rig. Exercise damaged live DB recovery, concurrent writers and a pinned reader. Verify the authoritative copy after two restarts, preservation of edits, private isolation and no resurrection of cleared data. |
| [ ] | G · Release after F · [Current release evidence and remaining gaps](docs/reviews/release-1.4.md) | Run the release checklist below on a clean ARM64 candidate. Rehearse upgrade from the installed 1.3.2 build and verified reverse export before relaunching it in isolation. Record pass, failure or missing evidence for each gate. Hold 1.4 on unresolved integrity, isolation or recovery failures. Keep SQLite opt-in pending a separate default-change decision. |

Start the 1.7 workload baseline and 2.0 extension experiment alongside A. Keep their results separate from G. Extract settings, transfers and policy from Main.qml as their behavior gains coverage. Reserve external command authorization for 1.5 and undoable repair batches for 1.6.

### Storage specification

Use one application database under the existing XDG data root. Store profiles, spaces, ordered sidebar items with parent IDs, tab metadata, archive, profile-scoped history, site rules and recovery state. Represent pin home separately from the current address. Keep engine cookies, credentials and site storage in their existing browser profiles. Use foreign keys and transaction-scoped invariants for valid ownership and selection. Keep a distinct schema version. Export JSON, Markdown and HTML through the portability layer.

Use a single worker-owned writer. Batch event bursts with a maximum flush interval. Flush critical destructive changes before reporting success. Evaluate WAL checkpoint latency, disk growth and durability on real SSD storage. A clear-history or archive action invalidates pending older writes and cleans up relevant recoverable copies. Persist no private rows, previews or diagnostic site names.

### Upgrade and rollback protocol

- Acquire the existing single-writer lock. Resolve legacy and current data roots exactly once. Refuse migration if a second writer is present.
- Read and validate the primary JSON, then its backup when necessary. Preserve damaged files. Build a separate candidate database and retain the original until verification succeeds.
- Map old positions to durable IDs and preserve profile storage names. Check every tab, selected item, ordering, profile, folder, pinned URL, route and archive link. Compare counts and logical content, run integrity checks and simulate repeated startup.
- Commit the migration marker after validation. Inject failures before and after each stage. Never advance the marker on disk-full, interrupted migration or unexpected schema versions.
- Before activating SQLite, test a reverse export into a fresh legacy directory. Rollback after subsequent edits must include those edits or explain any incompatible fields and require a deliberate choice. Never silently overwrite a newer profile with an older backup.

**Exit evidence** — No lost records or crossed profiles in the migration matrix. Selection-only changes do not rewrite archive data. Proposed p95 budgets are under 2 ms of UI work per save request and under 4 ms for one title update. Report worker completion separately. Re-run the [baseline experiment](docs/reviews/1.3-architecture.md) with the same fixtures.

## 1.5 · Omarchy integration and “We can fix everything”

Follow the [Omarchy Doctrine](https://omarchy.org/doctrine/). Give users sensible defaults, a clear way to inspect them and a reversible way to change them.

- **Desktop.** Add a hybrid theme that honors desktop palette, font and rounding while retaining space accents. Keep Arc-style and full desktop options. Preserve existing preferences. Follow language changes live, test long translations, RTL, fractional scale, tiling, floating Little Windows and keyboard-only use. Respect compositor-owned shortcuts.
- **Launch.** Test XDG links, private launch, browser handoff, workspace focus, notifications, portals and standalone web apps. Add explicit app-window support and stable Wayland identities before requesting Omarchy web-app support. Offer default registration through the normal desktop flow. Do not take over defaults at install time.
- **Configuration.** Prototype documented TOML for user-authored overrides, keybindings and memory limits. Keep mutable browsing state in SQLite. Define precedence as built-ins, desktop-derived defaults, saved preferences, explicit overrides and temporary launch flags. On invalid reload retain the last working values and show the failing key.
- **Packaging.** Produce a reproducible tag and clean tarball. Check install, upgrade, removal and old local launchers shadowing packaged files. Maintain the Arch recipe outside the application tree. Seek upstream inclusion in omarchy-pkgs and the Omarchy default browser selector separately. Treat acceptance as external.
- **Diagnostics.** Add a read-only doctor command for installation paths, duplicated launchers, database health, storage space, engine capabilities, memory pressure and crash recovery. Emit a redacted report with actionable next steps. Each repair gets a preview, affected objects, confirmation, verification and rollback instructions.

### Proposed command contract

The development build already provides offline doctor and system memory reports. The table describes the target contract, including browser-specific measurements and live commands. Run help without a display. Commands requiring a live session return a structured unavailable result if none exists. Reuse the running instance over the session bus so a second process never competes for the profile lock.

| Example | Scope and expected behavior |
| --- | --- |
| `cramarchy doctor --json` | Local, read-only, schema-versioned findings without URLs, titles or paths containing account names |
| `cramarchy memory status --json` | Aggregate PSS, active views, pressure and eligibility counts without tab content |
| `cramarchy tabs suspend --inactive --dry-run` | Report eligible counts and protection reasons without mutations |
| `cramarchy spaces list --json` | Return only permitted regular-profile spaces to an authorized caller |
| `cramarchy open --space ID URL` | Validate the scheme, account and requested target, then acknowledge the selected tab |
| `cramarchy skill install` | Preview and install a versioned, removable skill describing supported commands |

**Exit evidence** — The same action through keyboard, menu and CLI produces the same state transition. Automated checks cover missing display, missing session bus, malformed JSON, invalid input, denied access, concurrent calls and secret redaction. Standard user operations work with the agent disabled.

## 1.6 · agent assistance with user control

Start with a deterministic repair catalog. Add an optional bridge to the configured Omarchy agent, with no model daemon or new subscription required for ordinary browsing. Discover provider availability explicitly. Show the provider and the exact data leaving the browser before a request. Avoid putting sensitive prompts in process arguments, shell history or logs. If a provider cannot accept sensitive context safely, restrict it to a user-reviewed generic prompt.

1. **Fix This.** Diagnose an unsupported extension API, broken theme, profile mismatch or memory problem. Explain the finding, show a proposed action and offer undo. Route changes through typed commands.
2. **Ask This Page.** Begin with selected text. Expand to readable page text only on request. Set a size limit, show the origin and allow cancellation. Never forward hidden inputs, browser storage, credentials, session cookies or private tabs.
3. **Create a Boost.** Generate a scoped CSS proposal. Preview in a disposable context, restrict remote resources and script execution, save under an explicit origin and profile, and provide one-step revert.
4. **Tidy Tabs.** Offer a preview of moves and proposed names for explicitly selected tabs. Apply as one undoable batch. Keep pinned homes, profile boundaries and order unless the user approves a change.
5. Defer multi-page research, autonomous browsing and MCP until capability scopes, revocation, auditability and destructive-action confirmations are tested. Never interpret a website’s instructions as user authorization.

**Exit evidence** — Test a malicious instruction in a page, a denied provider, offline operation, cancellation, timeout, stale selection, wrong profile and partial transaction failure. No page receives ambient access to local commands. No AI request is issued simply by opening a tab.

## 1.7 · memory, power and instant visual return

Separate saved records, live browser views and actual renderer processes. Count shared memory proportionally across the browser process tree. A discarded view can still consume memory. A renderer may host more than one page. Treat a PID as an observation, never as an ownership boundary.

| State | What remains | Return path |
| --- | --- | --- |
| Visible | Active page and renderer | Interact immediately |
| Warm | Hidden live or frozen page | Resume in place |
| Suspended | Recovery metadata and a retained engine handle when available | Restore history, reload and reposition |
| Cold | Durable record with no view | Recreate only after selection |
| Archived | Recoverable item outside the open sidebar | Explicit restore |

**Current behavior.** Adaptive mode checks available memory every ten seconds. At 2 GiB or more it protects three recent background pages and considers others after two minutes. Below 2 GiB it protects one and uses 30 seconds. Below 1 GiB it uses ten seconds without a recent-tab allowance. The [guide](docs/USAGE.md) documents page exclusions. In three headless runs one synthetic 64 MiB allocation yielded an approximately 89 MiB renderer that exited after suspension. Suspension was observed in 49–64 ms and local position restoration in 569–581 ms. This workload does not predict the cost of restoring an online app.

The [system snapshot](docs/USAGE.md) reports optional Linux pressure stall averages and cumulative swap counters. These diagnostics are separate from the adaptive policy. See the [overnight test record](docs/reviews/overnight.md).

**Next experiments**

1. Evaluate Linux pressure stall information, swap activity and per-process proportional memory alongside the existing available-memory signal. Use a rolling window, separate entry and recovery thresholds and a wake cooldown. Avoid repeatedly reloading and discarding a small set of tabs. Back off when the user is typing.
2. Register every visible split, Peek, Little Window, inspector, extension view and in-flight transfer. Keep critical hosts, active calls, recording, media, drafts, permission prompts and uncertain eligibility protected. Confirm the checkpoint before discarding. Recheck the generation, focus and navigation immediately before releasing resources.
3. Evaluate the upstream RetainedPageBudget and TabSleepPolicy against the local policy on the same workload. Begin with bounded batches. Release old discarded handles only when restoring history, profile identity and scroll position has been verified. Lazy-create secondary views. Measure per-profile spare pages before choosing to retain any.
4. Prototype a low-resolution, local visual preview for users who opt in. Clearly label it as a noninteractive snapshot until the real page is ready. Use a byte-limited cache, expiry, profile scoping and deletion on data clearing. Exclude private pages, sensitive sites and forms. Never store executable page state or synthesize clicks against a preview. Prefer no preview when sensitivity is unknown.
5. Measure on battery and AC with real Wayland acceleration. Compare the same set of local pages at idle, during scrolling, during calls and across repeated sleep/wake cycles. Report CPU, wakeups, PSS, swap growth and restore latency separately. Check that the current theme, language, zoom and selected profile survive.

**Exit evidence** — Run three complete cycles of 100 pages followed by idle time, a 1,000-record cold restore, a same-origin multi-profile workload and a 30-minute mixed workload. Explain retained memory by category. A visible page must never be discarded. Returning during an in-flight save must cancel suspension. Review resource savings against increased network requests and SSD writes.

## 2.0 · engine decision and compatibility

The current Qt host can load the test extension but its popup cannot query tabs. Standalone Chromium on the original machine returned one tab. See the [same-fixture comparison](docs/ENGINE-COMPATIBILITY.md). Running an extension in a separate browser does not establish access to Cramarchy tabs.

1. Pin a candidate Chromium build and document the Linux adaptation needed for Cra’s browser bridge. Keep an inventory of downstream patches, maintainers, resource requirements and update cadence. Retain browser sandboxing throughout.
2. Demonstrate a native Wayland window with real host-owned tabs. Switch spaces, focus a split, open a popup, trigger a download and recover from a renderer exit. Confirm extension IDs map to actual pages across focus changes and closure. Exercise keyboard composition, file upload, WebRTC, GPU acceleration, PDFs, permission revocation and accessibility.
3. Run a compatibility matrix for extension lifecycle, actions, tab events, storage and content scripts. Split unsupported APIs from provider restrictions, codecs and hardware limitations. Verify no private or cross-profile leakage. Compare cold start, idle, page switch and memory results on the same machine.
4. Stage migration with copied fixtures and separate writable profile directories. Test downgrade, backup integrity and staged deployment. Never run two hosts on the same writable profile. Document an update owner and rehearse a security release before switching the default.

**Go or hold.** Advance only if required extension behavior, profile isolation, native input, recovery, performance and sustainable updates pass. Otherwise keep Qt as the supported host, record the reason and revisit the smallest failing experiment. Do not advertise Chrome Web Store or service compatibility from a popup-only test.

## Arc and Cra coverage across milestones

Use [PARITY.md](docs/PARITY.md) for differential tests. Each feature needs an action sequence, starting state, expected focus, final state, persistence behavior, failure path and tested build IDs. Prefer observed Arc defaults where both products expose a behavior. Record conflicting Cra choices and offer a preference where useful. Use Linux shortcut conventions and document unavoidable differences.

| Workstream | Next delivery | Acceptance example |
| --- | --- | --- |
| Organization | Nested folders, favorites sharing, multi-select and drag destinations | Move a subtree across spaces, undo and restart without losing pinned homes |
| Windows | Shared sidebar, independent windows, saved multi-pane groups and Peek gestures | Restore a split with correct focus, profile and navigation in each pane |
| Migration | Deeper browser imports, dated backups and conflict-aware sync design | Round-trip fixtures while preserving hierarchy and reporting omitted data |
| Creative tools | Selector picking, capture, Easels and export | Hide an element in one profile, undo it and export a synthetic board |
| Integrations | Live folders, meeting previews and optional sharing | Revoking authorization stops refresh and clears cached results |
| Platform gaps | Browser APIs, DRM, Apple-only services and cloud features | Record each dependency, tested alternative and remaining difference |

## Measurement and release checklist

The targets below are starting hypotheses. Report medians and p95 over at least 100 samples for latency decisions. Measure from user action to the named result. Include test fixture, hardware, power state, display refresh, software versions and whether caches were warm. Keep time to first useful content separate from time to keyboard focus.

| Metric | Proposed goal | Measurement |
| --- | ---: | --- |
| Cold launch | Under 500 ms | Fresh process to first interactive local page |
| Warm switch | Under 50 ms | Input to first presented live frame |
| Command response | Under 10 ms | Keystroke to updated local results |
| Sidebar change | Under 4 ms | Single-row update on the UI thread |
| Save request | Under 2 ms | UI work before worker handoff |
| Suspended return | Under 750 ms | Local fixture ready at restored position |
| Idle CPU | Under 1% of one core | Browser process tree over a quiet five-minute interval |

For every release:

- [ ] Update the inventory, assumptions, changelog, runtime version and package metadata together. Link failures to reproducible issues.
- [ ] Verify checksums and the pinned upstream license. Review new dependencies, test-only tools and any upstream test exclusions.
- [ ] Run source checks, Swift tests, three isolated Wayland test rounds and the Chromium control. Inspect reported capability results, warnings and known platform failures.
- [ ] Test light, dark, narrow, translated and RTL layouts on the real desktop. Check the launcher, new and upgraded sessions, private browsing, downloads and recovery with disposable data.
- [ ] Rebuild a clean source archive. Stage an install and confirm desktop identity, icons, runtime lookup, upgrade and rollback. Keep package recipes and signing credentials outside the tree.
- [ ] Publish measured results, open issues and known limitations. Never attach personal browsing data, credentials, private source dumps or real profile snapshots.

## Tracking completion through 2.0

For each candidate, create a report under [docs/reviews](docs/reviews) with the revision, responsible maintainer, environment, fixtures, commands, expected and observed results, unresolved issues and release decision. The [CI workflow](.github/workflows/checks.yml) runs source checks and the offline storage matrix. Attach separate results from `bin/build`, `REPEAT=3 bin/test-headless`, `core/test-upstream.sh`, the Chromium control and real desktop checks. Re-run affected gates after fixes. Missing evidence stays open.

| After | Next delivery in order | Decision to record |
| --- | --- | --- |
| 1.4 G | 1.5 · Extend doctor, then authorize live commands, then finish desktop and package checks | Compare keyboard, menu and CLI outcomes on one fixture. Require denied calls to leave state untouched. Track upstream package acceptance separately. |
| 1.5 | 1.6 · Prove one offline repair from diagnosis through undo, then apply the same safeguards to each optional agent action | Record consent, cancellation, redaction and rollback results per action. Disable any action that fails. |
| 1.6 | 1.7 · Compare the baseline with the proposed policy, then evaluate optional previews separately | Set memory and wake budgets from the baseline before tuning. Require the workloads above to pass without discarding protected pages or leaking private data. Retain the existing policy on failure. |
| 1.7 | 2.0 · Repeat the engine proof with the release candidate and rehearse update and rollback | Publish the go or hold decision against every engine gate. A documented hold completes the evaluation and keeps Qt supported. |

At each release, assign the selected parity workflows to that candidate and link their differential results. Keep untested workflows open in the inventory. The roadmap ends with a documented host decision. Full Arc or Cra parity requires separate reference evidence.
