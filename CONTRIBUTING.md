# Contributing

Start with [PLAN.md](PLAN.md) and the [behavior inventory](docs/features.html). Include the observed behavior, desired result, architecture, browser version and steps using a disposable profile. Keep personal URLs, tokens, session files and actual profile databases out of reports and fixtures.

## Completing development work

Review the diff, run the relevant checks, commit the intended files and push the working branch to GitHub. Verify that the remote branch points to local HEAD and check for remaining changes before reporting completion. If a push fails, report what remains unpublished. Keep work local when explicitly requested.

## Local checks

Run `bin/test-storage` for a fast offline check on Linux with CMake, C++17, Qt Core 6.4+, SQLite and Python 3. It builds a temporary test driver and runs the memory parser tests and migration and recovery matrix without Swift, WebEngine or a display.

Run `bin/test-power` on an x86_64 Linux test host with rootless Podman for full-volume and virtual power-cut checks. See the [recovery guide](docs/STORAGE.md#full-volume-and-virtual-power-loss-checks) for isolation details.

Run `bin/build`, `core/test-upstream.sh`, `REPEAT=3 bin/test-headless` and `scripts/check-tree.sh`. Inspect the window on light and dark themes and at narrow widths for UI changes. Record which checks actually ran. A successful extension probe can report an unavailable API. For performance changes include the build type, workload, sample count and units. Use [the architecture review](docs/reviews/1.3-architecture.md) as a baseline.

Run `tests/messages.sh` after building to check notification and dialog focus with disposable Cyberpunk, dark and light palettes at 100%, 125%, 150% and 200% scale. The script writes paired PNGs under a new build directory. Inspect the address field, button focus ring, recovery banner, wrapping and frame edges. The script checks behavior and geometry automatically. It does not compare pixels against golden images.

## Updating Cra

Review an exact upstream commit in a separate checkout. From the root of Cramarchy, run the following with the checkout path and reviewed SHA.

```sh
scripts/update-cra-core.sh /path/to/cra FULL_40_CHARACTER_SHA
git diff --stat
git diff -- third_party/cra/LICENSE core
scripts/update-cra-core.sh --check
```

Inspect all changed upstream files, the extracted SearchEngine declaration and the assumptions in core/test-upstream.sh. If a module was removed from the allowlist, reconcile the obsolete files shown by the checksum inventory before proceeding. Keep upstream sources verbatim, with Linux adapters in core. Never automatically merge upstream main. Recheck attribution and run the full suite before committing a vendor update separately.

Use `bin/test-headless --browser importAndSettings largeSidebar` to run individual browser cases on a disposable display. For 100 command samples use `CRAMARCHY_COMMAND_BENCH=1 bin/test-headless --browser queuedSidebarCommands`. These targeted runs omit the other CTest targets.

## Release

After a clean build, run `bin/test-headless --staged` with desktop-file-utils and binutils installed. It uses a temporary DESTDIR, checks the desktop entry, icon, licenses, documentation and relative Swift library resolution, then runs the storage and isolated launcher tests against the staged executable. The wrapper removes the temporary install on exit. For a cross-version rehearsal, set `CRAMARCHY_132_BINARY` to the absolute path of a trusted, separately staged 1.3.2 executable. The test creates a disposable session, writes edits in SQLite, rolls back and checks that both versions can reopen and edit the exported JSON.

Use release tags in the form `vMAJOR.MINOR.PATCH`. Keep the CMake version, runtime version, inventory and changelog aligned. Build from a clean source archive, test install under a staging prefix and check the desktop entry and relative library lookup. Arch packaging belongs in a separate packaging repository. An Omarchy distribution submission requires separate review. Never publish a build containing developer profiles or local toolchains.

The push and pull request workflow checks source integrity and offline storage on GitHub-hosted runners. Run native tests locally in an isolated ARM64 environment. Never run untrusted pull requests on a personal workstation or a persistent self-hosted runner.
