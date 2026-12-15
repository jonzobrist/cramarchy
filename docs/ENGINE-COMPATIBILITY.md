# Browser engine compatibility decision

## ARM64 control on 15 December 2026

The same Manifest V3 popup from [the extension fixture](../tests/extension/popup.js) ran with the tabs permission and a temporary profile in both browsers. It calls `chrome.tabs.query({})` and records the result in its document title.

| Host | Result | What the result establishes |
| --- | --- | --- |
| Cramarchy 1.3.0, qt6-webengine 6.140.0-2 | `Tab query failed: chrome.tabs.query is not a function` | The popup ran and the host did not supply the method. Three isolated runs reproduced this. |
| Omarchy Chromium 159.0.8154.58 | `Tabs returned: 1` | The same request succeeded for a Chromium-owned tab. |

Run `python3 tests/chromium-control.py` from the checkout for the Chromium control. Run the browser suite from [the test instructions](USAGE.md) and inspect the output of `extensionCapability` for the Qt result. The Qt test verifies execution of the popup. An unavailable API does not turn that test red.

The 1.4.0-dev retest reproduced the same Qt query failure. The Chromium control now also opens a background tab, selects it, verifies its identity, returns to the extension page, closes the new tab and checks the remaining active tab. A loopback resource waits for the extension to finish before Chromium captures the result. This proves the APIs work on Chromium-owned tabs. Cramarchy still uses Qt views and has no Chromium tab mapping.

## Decision and next proof

Keep the Qt build usable while evaluating a browser host that owns the actual tabs. Installing an extension in a separate Chromium process would leave the extension operating on the wrong tabs. The control does not establish that a different host will give Cramarchy full compatibility.

1. Use disposable profiles and two local origins. Create a regular browser window with two spaces, a split, a lazy tab and a second profile. Map sidebar IDs to the candidate host’s tab and window IDs. Compare the active tab, title and origin against the actual visible pane.
2. Run the fixture inside that window. Extend it to check tab creation, selection, closing, action popups, content scripts and extension storage across restart. Verify that private windows and other profiles do not leak into results.
3. Exercise native Wayland focus, IME entry, drag-and-drop, downloads, fullscreen, permissions, audio and video. Require browser sandboxing and normal update support. Repeat the 1,001-tab startup measurement and compare peak memory and switch latency on the same display.
4. Keep profile data separate until migration and rollback tests pass. Import copies of sidebar fixtures first. Never point two different engines at the same writable user profile.
5. Only replace the default host once these tests and the existing behavioral suite pass. The reference comparison in [the parity plan](PARITY.md) remains necessary for the Mac interaction details and remote features.
