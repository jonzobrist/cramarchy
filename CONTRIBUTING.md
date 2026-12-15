# Contributing

Start with [PLAN.md](PLAN.md) and the [behavior inventory](docs/features.html). Include the observed behavior, desired result, architecture, browser version and steps using a disposable profile. Keep personal URLs, tokens, session files and actual profile databases out of reports and fixtures.

## Local checks

Run `bin/build`, `core/test-upstream.sh`, `REPEAT=3 bin/test-headless` and `scripts/check-tree.sh`. Inspect the window on light and dark themes and at narrow widths for UI changes. Record which checks actually ran. A successful extension probe can report an unavailable API. For performance changes include the build type, workload, sample count and units. Use [the architecture review](docs/reviews/1.3-architecture.md) as a baseline.

## Updating Cra

Review an exact upstream commit in a separate checkout. From the root of Cramarchy, run the following with the checkout path and reviewed SHA.

```sh
scripts/update-cra-core.sh /path/to/cra FULL_40_CHARACTER_SHA
git diff --stat
git diff -- third_party/cra/LICENSE core
scripts/update-cra-core.sh --check
```

Inspect all changed upstream files, the extracted SearchEngine declaration and the assumptions in core/test-upstream.sh. If a module was removed from the allowlist, reconcile the obsolete files shown by the checksum inventory before proceeding. Keep upstream sources verbatim, with Linux adapters in core. Never automatically merge upstream main. Recheck attribution and run the full suite before committing a vendor update separately.

## Release

Use release tags in the form `vMAJOR.MINOR.PATCH`. Keep the CMake version, runtime version, inventory and changelog aligned. Build from a clean source archive, test install under a staging prefix and check the desktop entry and relative library lookup. Arch packaging belongs in a separate packaging repository. An Omarchy distribution submission requires separate review. Never publish a build containing developer profiles or local toolchains.

The push and pull request workflow checks source integrity on a GitHub-hosted runner. Run native tests locally in an isolated ARM64 environment. Never run untrusted pull requests on a personal workstation or a persistent self-hosted runner.
