# Changelog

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
