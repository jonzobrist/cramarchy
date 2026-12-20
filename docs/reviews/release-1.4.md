# Cramarchy 1.4 release review

20 December 2026. Candidate based on `d3b5362`. Keep the development version and JSON default pending release verification.

## Recovery

On Thoth, `bin/test-power` passed ten cases in a disposable Debian guest. The full ext4 image rejected migration and rollback and recovered after space was restored. Nine abrupt QEMU shutdowns covered candidate creation, validation, rename, activation, primary and backup export, marker removal and both cleanup deletions. Each recovered state was checked on two boots. SQLite survivors were exported again and reopened. These tests do not simulate a physical controller losing cached writes.

## Command handling and desktop checks

Move and merge now validate live identities before dispatch. Tests cover duplicate labels, destination reorder, account changes, a replaced tab and an actual SQLite worker acknowledgement followed by rollback and reopening. The final commit remains synchronous. Repeat the [native timing matrix](overnight.md) before claiming a latency improvement.

The Thoth Wayland session passed skin persistence and confirmation targeting at 125% scale, including reversed layout. The separate desktopLayout test failed its keyboard-focus precondition on the live compositor. This leaves live keyboard navigation, translated labels and accelerated visual inspection open.

## Verification matrix

| Check | Result |
| --- | --- |
| Thoth x86_64 Release, Qt 6.12.1 | Three complete isolated Wayland rounds in 154.64 s. All five targets passed each round, including 53 browser and three transfer cases with zero skips. |
| 125% isolated display | Desktop layout and menu navigation passed. Live compositor focus remains unresolved. |
| Temporary installation | Desktop entry, relative library lookup and launcher passed. Staged 1.3.2 upgrade, SQLite edit, rollback, legacy edit and JSON reopen passed. |
| Offline storage | All three targets passed on Thoth and in emulated Debian ARM64. |
| Shared core | All 64 selected upstream Swift checks passed on Thoth. Rebuilt the ARM64 library from source with emulated Swift 6.1.2 and the generated Linux adapters. An ARM64 C caller verified URL parsing, zoom and archive limit. |
| Extension control | Standalone Chromium passed query, create, select, close and re-query. The existing Qt tabs API gap remains. |
| Recovery | Ten full-volume and virtual shutdown scenarios passed. Physical power interruption remains unverified. |

## Decision

Hold the stable release. Bubbles was offline during this pass. The [previous native ARM64 results](overnight.md) predate the changes to command handling. Repeat the clean build, three native rounds, staged upgrade and latency measurements on Bubbles with the independently built core. Check live desktop focus, rendering and translated controls, and use a dedicated physical recovery rig before signing off. No installation, default-branch merge or release tag was performed.
