# Arc and Cra parity plan for Omarchy

The release target is the desktop workflows in [the feature inventory](features.html), the registered Cra commands and the searchable preferences at upstream revision 1f1e0bea. The baseline is Arc for Mac as observed in [the parity audit](https://github.com/VictorKildahl/cra/blob/1f1e0beaf24f61591144e8392c03c66371cb9e95/docs/arc-parity.md) and Cra’s implementation where Arc has no equivalent. Compare actions, resulting state, focus, saved data and error paths. Use Linux keyboard conventions. When the two browsers disagree, prefer Arc’s documented default and retain Cra’s alternate as a setting where feasible. Record both behaviors. Keep historical, mobile and platform-dependent items visible.

[Compare desktop browser workflows and gaps](browser-comparison.html)

## Everyday browsing acceptance checks

For 1.4, test these interactions on Thoth with disposable profiles. Track comparison against a running Arc or Cra build separately. Passing the storage suite alone cannot establish desktop parity.

| Workflow | Current evidence | Remaining acceptance check |
| --- | --- | --- |
| Return to a page | `recentTabChooser` exercises recent order, reverse wrap, Escape and Ctrl release within one space. | Compare held-key timing, focus return and previews against the reference browsers. |
| Arrange a sidebar | `sidebarDragOrder` exercises pointer drag, active selection, serialized order and rejection of stale or pinned targets. | Drag into nested folders and across spaces, undo, then restart and check pinned homes and account ownership. |
| Work side by side | The second pane opens URLs in a separate profile. | Save two existing tabs as a group, switch spaces and reopen it with both page histories, accounts and keyboard focus intact. |
| Follow a link without losing context | Peek can promote its live page to a tab. | Compare gestures from pinned and ordinary tabs, dismissal focus and promotion after redirects. |
| Open another window | Little Window provides a separate browsing surface. | Change a shared sidebar in one full window and observe the other while keeping each window’s selection independent. |

Prioritize folder and space drop targets next, followed by persistent split groups and shared windows. Use the larger inventory to track remaining scope.

## Execution order

| Stage | Delivery | Exit check |
| --- | --- | --- |
| 1. Identity and recovery | Named profiles, space settings, tab lifetime, pinned resets, sidebar movement, archive scope | Two spaces sign in independently at the same origin, survive restart, and keep their data after moves. Old JSON sessions and private windows still work. |
| 2. Navigation | Peek, promotion, Little Window, link routing, tab switching, custom searches, clipboard, find, history and shortcut help | Replay link gestures, redirects, escape, promotion, back and forward, and focus changes with loopback pages. |
| 3. Migration | Portable HTML and Markdown, browser importers, nested folders, exports, restore points, sync | Round-trip synthetic fixtures, compare tree structure and omitted fields, reject malformed input, recover from interruption and resolve concurrent edits. |
| 4. Engine compatibility | Extension installation, persistence, toolbar actions, profiles, DevTools, printing, PDF, codecs, media, WebRTC, permission and privacy controls | Run the same site and extension probes on the packaged ARM64 engine and reference browsers. Verify API results, persistence and revocation. Require a different engine integration if the host lacks required APIs. |
| 5. Windows and organization | Independent and shared windows, multi-pane tab groups, drag targets, container tabs, per-space themes, hover cards, keyboard remapping | Replay all window, split and cross-space cases from the Mac snapshots, including restore, collapse, fullscreen and keyboard-only operation. |
| 6. Creative tools | Boosts, captures, Easels, library and media workflows | Compare per-site styling, persistence, edit history, capture dimensions and export files against reference fixtures. |
| 7. Services | Live folders, previews, AI, automation, accounts and sharing | Validate with authorized test accounts, offline behavior, opt-out and data deletion. Record service dependencies and incompatible APIs individually. |
| 8. Differential release | Run every inventory entry against a pinned Mac reference and the packaged Omarchy build | Publish pass, difference, unsupported or blocked for each case, with build IDs, reproduction steps and timings. Keep any difference open. |

## Release practice

A feature in source earns Implemented. A tested portion of a larger workflow remains Partial. Verified means the named check passed, not that a full reference comparison passed. The inventory counts product features separately from commands and settings. Do not count untested or unavailable services as successes.

For each build, run the selected upstream Swift tests, isolated Wayland browser tests and portal tests. Check fresh, legacy and private sessions with temporary data directories. Record the time from browser construction to keyboard focus with 1,001 records and the number of loaded views. Track page-load, tab-switch and memory measurements separately. Compare captures at normal and narrow widths. Do not publish any actual personal session data.

## Dependencies for exact parity

The upstream checkout provides Mac source and historical observations. This repository includes selected fixtures. It has no running Arc or Cra Mac instance for live differential tests. Qt WebEngine's existing Manifest V3 probe reports chrome.tabs.query unavailable. Apple-only frameworks, remote account services and provider access require separate validation. An alternative implementation that achieves the same user workflow must still disclose any difference in interoperability. Keep platform limitations and test-environment limitations distinct.

## 1.3.0 implementation checkpoint

The desktop inventory contains 267 entries. The 63 verified checks, 37 implemented entries, 43 partial workflows, 13 unverified entries and 111 missing entries measure local coverage. No entry has passed a live Mac comparison in this environment.

| Area | Evidence in this checkout | Next check or dependency |
| --- | --- | --- |
| Profiles and spaces | `spaceProfiles`, `spaceDock`, `organizationActions` cover shared-origin storage, profile selection, dock dragging, archive recovery, edge reveal and pinned resets. | Compare actual sign-in flows, multiple regular windows, cross-space dragging and folder nesting. |
| Navigation | `searchShortcuts`, `linkRouting`, `spaceProfiles` and `sharedCore` exercise keyword matching, Tab scoping, external routing, Little Window promotion, live Peek promotion and clipboard output. | Compare modifier gestures, focus and back-stack behavior. Little Window opens a fresh tab at the URL. |
| Transfer | Portal fixtures cover HTML, Markdown, JSON, cancellation and Chromium bookmark extraction. | Check real browser exports, malformed trees, credential exclusions and profile mapping. |
| Engine | `installedExtension` covers enabled and disabled restarts, then uninstall. The popup probe runs but reports the missing tabs API. `developerToolsAndFiles` attaches DevTools and checks PDF bytes, Reader text and clipboard image dimensions. | Evaluate a Chromium browser shell with full extension APIs before claiming Chrome parity. Re-run the same extension fixture and profile isolation checks on each candidate. |
| Styling and performance | `splitBrowser` checks Boost rendering and isolation. `backgroundTabs` checks freeze and resume. `largeSidebar` measures time to focus with lazy views. | Measure real memory, tabs with media, automatic discarding, live conferencing and hardware acceleration on ARM64. |
| Reference and services | No Mac, remote account or proprietary cloud pass recorded. | Obtain reference build IDs, side-by-side traces, authorized service fixtures and providers. Keep unsupported behavior visible in the inventory. |

### Reproduction on Linux

Build and run the suites in [README.md](USAGE.md). Use an isolated compositor with a fresh temporary data directory. Set `CRAMARCHY_TEST_CLIPBOARD=1` only there to include image and link clipboard checks. Run `ctest --test-dir build --repeat until-fail:3 -V` to record timing and extension results. A passing extension probe only confirms that the probe ran. Inspect its reported API result separately.
