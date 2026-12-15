# Cramarchy

![Cramarchy running on an isolated Omarchy ARM64 desktop with sample tabs](docs/preview.png)

A keyboard-first browser for Omarchy and ARM64 Linux. Organize work in spaces, keep profiles separate and suspend idle tabs on a memory-constrained laptop. Inspired by Arc and built with selected [CraCore](core/README.md) components from [Cra](https://github.com/VictorKildahl/cra).

**1.4.0-dev · experimental.** The 1.3.2 launcher baseline and this development build use Qt WebEngine. JSON remains the default. Read the [isolated SQLite trial and rollback guide](docs/STORAGE.md) before testing the new storage path. Chrome extension support is incomplete. Keep a backup before importing real data. Neither a GitHub checkout nor building the project changes the default browser.

[Roadmap](PLAN.md) · [User guide](docs/USAGE.md) · [Feature inventory](docs/features.html) · [Engine findings](docs/ENGINE-COMPATIBILITY.md) · [Contributing](CONTRIBUTING.md)

Open the local file `docs/features.html` in a browser to filter the inventory. The status labels describe Linux implementation and tests. Live Mac comparisons are still pending.

## Build

Tested on Omarchy aarch64. Use CMake 3.21+, a C++17 compiler, libxml2, SQLite 3.38+ with JSON support, Qt 6.10+ with Base, D-Bus, Network, Concurrent, Declarative, Quick Controls, SVG, Wayland, WebEngine Quick and Test. Install a Linux Swift toolchain with its static standard library, LLD and llvm-objcopy. See [Swift toolchain notes](core/README.md) for the tested environment. Selected upstream sources ship in this repository. No separate Cra checkout or network fetch is needed to compile.

```sh
bin/build
core/test-upstream.sh
bin/test-headless
QT_QPA_PLATFORM=wayland ./build/cramarchy
```

The isolated test wrapper requires Sway with headless pixman support, a user runtime directory, Bash, coreutils and D-Bus. For a regular Wayland session use `bin/test -V`. To install the launcher for your user, run `cmake --install build --prefix ~/.local`. Quit the previous browser before launching the new binary. Both use the same data directory.

## Start here

- **Ctrl+T** searches commands, tabs and spaces. Type a site and press Tab for a scoped search.
- **Shift+Esc** opens the task manager. Adaptive suspension is opt-in. Reloading a page can lose unsaved work.
- **Ctrl+,** opens settings. **F1** shows the running version and shortcuts.
- **Ctrl+Shift+N** opens a private window. The launcher accepts `--private`, `--incognito`, `--private-window`, `--inprivate` and `--temporary-profile`. Use `cramarchy --help` or `--version` without a running display.

The application is MIT licensed. See [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md).
