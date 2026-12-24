# Cramarchy — 1.4.0-dev for ARM64

[Try the new storage path in isolation and check system memory](STORAGE.md)

[Read the behavior parity plan](PARITY.md)

[Browse the Arc, Cra and Cramarchy feature comparison](features.html)

[CraCore portability audit and test instructions](../core/README.md)

Copy, archiving and PDF confirmations appear below the toolbar for about five seconds. Hover to keep a message visible. A newer message replaces the previous one. Use **Undo** to restore the specific archived tab, or **Show folder** to locate a saved PDF. Ctrl+Shift+T still restores the most recently closed tab after the message disappears.

When a confirmation opens, check the highlighted button. Destructive prompts start on the safe choice. Press Tab to change buttons or Escape to cancel. Save failures remain in the sidebar. **Retry save** writes the current session and does not repeat a rejected operation.

Drag within a section to reorder tabs. Right-click a tab and choose **Move to folder…**. Enter a path such as `Work/Research` to create nested folders. Up to eight levels are shown. Existing slashes in folder names also create levels. Folders exist while they contain tabs.

Ctrl-click rows to select or deselect them. Drag a marked row onto a folder to pin the selection there, or onto a space icon to move the selection. **Undo** reverses a group move while the original tabs and destinations are still valid. Transfers between different profiles require individual confirmation and reopen the address.

Drag a background tab onto the main page or choose **Split with current tab**. Both pages retain their existing renderers. F6 switches focus. Closing the split leaves the tab available. Restart reopens the active pair by tab ID and URL. Unsaved form data and page history are live-session state only.

Press Ctrl+N to open a window with a shared tab list. It uses another available tab in the current space or opens a new one. Ctrl+T creates a tab and Ctrl+L edits its address. Each live tab has one host. Choosing a tab already on display in a companion raises its owner from another companion. Choosing it in the main sidebar returns it to the main window. Closing the companion with Ctrl+W keeps its tab. Closing the main window closes all companions. Window layout is not restored.

Hold Ctrl and press Tab to see recently used tabs in the current space. Keep pressing Tab to move through the list, or Shift+Tab to go back. Release Ctrl to switch, or press Escape to stay on the current page. A quick Ctrl+Tab returns to the last tab.

The sidebar organizes tabs by space. Existing spaces keep the original left profile. Use **Space settings and profiles** to create or assign another profile, pick a search engine and choose a gradient. Spaces assigned to one profile share site data. The separate **Open URL in second profile** command and a fresh Ctrl+\ split use an independent right profile. Profiles persist between launches. The default layout follows [Cra’s Mac reference](https://github.com/VictorKildahl/cra/blob/1f1e0beaf24f61591144e8392c03c66371cb9e95/docs/screenshots/cra.jpg). Use **Settings → Browsing → Skin** to switch between **Cyberpunk** (default), **Follow Omarchy** and **Space gradients**. Existing desktop followers keep their preference. Regular windows save the selected skin. Chrome theme packages are unsupported.

Open the sliders button above the sidebar for the browser menu. **Copy and export** groups links, quotes, screenshots, saved pages and PDFs. **Browser tools** contains search shortcuts, link routing, download location, task manager and developer tools. Use the arrow keys to navigate and Escape to dismiss. Cyberpunk uses Inter when available and falls back to the system font.

From the repository root, with CMake, SQLite 3.38+ with JSON support, libxml2, a C++ compiler, Swift 6.1.2 for Linux with its static standard library and LLD, llvm-objcopy on ARM64, Qt 6 D-Bus, Declarative and Qt WebEngine 6.10 or newer installed:

```sh
cmake -S . -B build
cmake --build build -j4
QT_QPA_PLATFORM=wayland build/cramarchy
```

Switch spaces in the bottom dock. Drag icons to reorder spaces. Deleting a space archives its addresses in the neighboring space. Hide the sidebar and hover its edge to bring it back temporarily. Use **⋯** beside the space name to change its icon, create, rename, or merge spaces. Drag the sidebar edge to resize it. Double-click the edge to reset it. Merging moves the tabs and archive entries into the selected destination. Right-click a tab or favorite to favorite it or move it into a named folder. Enter an existing folder name to group pins together, or clear the name to move a tab back to Pinned.

| Shortcut | Action |
| --- | --- |
| Ctrl+T | Search commands, spaces, open tabs, folders and history. Click a result or use Down and Enter. Enter alone opens the typed address or searches the selected engine. |
| Ctrl+, | Open settings |
| F1 | Show shortcut help |
| Ctrl+Alt+N | Open a Little Window. Ctrl+Enter reopens its address in the chosen space. |
| Ctrl+Shift+A | Return to the most recent other tab |
| Ctrl+Shift+M / Ctrl+Shift+E | Copy a clean Markdown link or quote selected text |
| Ctrl+Shift+V | Paste and go in the address field |
| Ctrl+E | Find selected text |
| Ctrl+Shift+R | Reload without the cache |
| Ctrl+Shift+B | Edit a Boost for this origin and profile |
| Ctrl+P / Ctrl+Shift+S | Save PDF or complete HTML |
| F9 | Read page text and adjust its type size and colors |
| Ctrl+Shift+X | Drag a region of the active page to copy it as an image |
| F12 | Toggle Chromium DevTools |
| Shift+Esc | Show loaded sidebar views and configure idle tab policies |
| Ctrl+Shift+N | Open a private window |
| Ctrl+H | Search history or switch to Archive |
| Ctrl+F | Find text in the focused pane. Enter advances and Escape closes the field. |
| Ctrl+Tab / Ctrl+Shift+Tab | Choose recent tabs in the current space, forward or backward |
| Alt+Left / Alt+Right | Go back or forward |
| Ctrl+= / Ctrl+- / Ctrl+0 | Zoom in, zoom out, or reset |
| Escape | Leave a page’s fullscreen view |
| Ctrl+J | Show this session’s downloads |
| Ctrl+L | Edit the active address. Typing a different host on a pinned tab opens a Today tab. |
| Ctrl+Shift+C | Copy the active web address without known tracking parameters |
| Ctrl+D | Pin or unpin the current sidebar tab |
| Ctrl+W | Archive a Today tab, return a pin to its saved address, or hide the active right pane |
| Ctrl+Shift+T | Reopen the most recently archived tab |
| Ctrl+S | Toggle the sidebar |
| Ctrl+\ | Toggle split view |
| F6 or Ctrl+Shift+1/2 | Switch panes |
| Ctrl+Shift+Y | Flip the split orientation. Drag the divider to resize or double-click to flip. |
| Ctrl+1–8 / Ctrl+9 | Select a visible tab by position or the last one |
| Alt+1–9 | Select a space by position |
| Ctrl+R | Reload the active page |
| Ctrl+Q | Quit |

Cramarchy restores the selected tab, spaces, folders, and current and pinned addresses from `sidebar.json` in the application data directory. Background pages load when selected. By default, Today tabs inactive for 12 hours move into the archive at startup. Settings also offers one day, seven days and Never. The archive holds up to 10,000 entries. Page drafts and navigation history live only in the running views.

History stores up to 500 records and filters them by the active sidebar profile. The right pane uses its own profile and stays out of that list. **Clear history** removes visits for the active profile only. **Clear archive** removes archived items across all spaces. Both discard stale session backups. Open tabs, cookies and site storage are separate. If SQLite reports pending disk cleanup, the deletion has been saved. Close other database readers and Cramarchy will retry automatically, including after restart.

On startup Cramarchy validates the sidebar and can recover malformed JSON from `sidebar.json.bak`. It blocks fallback when profile ownership is ambiguous or the schema is unsupported. See [storage and recovery](STORAGE.md) before downgrading.

Launch `cramarchy --private` for a separate process with two off-the-record profiles. Private tabs and archives last until that window closes. Files you explicitly download stay on disk.

Right-click a tab to rename, duplicate, mute or unmute it. Unloading a background tab frees its view and discards unsaved edits after confirmation. The tab reloads on selection. **Open URL in second profile** loads the URL using the right pane’s own cookies and replaces whatever was displayed there.

## Navigation and performance

In Ctrl+T, type **github** and press Tab to search GitHub. Press Backspace in the empty field to leave that search. Choose **Site search shortcuts** to add keywords and opt in to ChatGPT search. The sliders menu also has **Links from other apps**. Exact host matches take precedence over the Little Window default. Right-click a tab to open Peek. Promoting Peek keeps its live page.

### System memory diagnostics

Run `cramarchy memory status --json` without a display or running browser. This read-only snapshot covers the whole Linux system. It omits process names, tabs, URLs and profiles. It does not change suspension behavior.

| Field | Interpretation |
| --- | --- |
| `availableMiB`, `totalMiB`, `swapFreeMiB` | Current system memory estimates in MiB. The existing missing-value sentinel is −1. |
| `memoryPressure.some` | Time during which at least one task stalled on memory. |
| `memoryPressure.full` | Time during which all non-idle tasks stalled on memory simultaneously. |
| `swapActivity.pagesInTotal`, `swapActivity.pagesOutTotal` | Cumulative pages swapped in and out since boot. These totals do not measure disk bytes or current swap use. |

Each pressure row includes Linux PSI averages `avg10Percent`, `avg60Percent` and `avg300Percent` over 10, 60 and 300 seconds, plus cumulative stall time in microseconds as `totalUs`. Full stalls are included in some stalls. Do not add them together. Missing or malformed optional measurements are JSON `null`. Zero is a measured value. The command can succeed without PSI or swap counters if available memory is readable.

For pages per second, subtract two readings of the same swap counter and divide by elapsed seconds measured with a monotonic clock. Use one machine and boot. Skip missing values, decreases and nonpositive intervals. For example, a rise from 100 to 140 pages over 10 seconds means 4 pages per second. A single sample cannot establish a rate.

### Adaptive memory saver

Press **Shift+Esc** and choose **Adaptive · save to disk and suspend**. Use the **Suspend** button beside an eligible background page to check just that tab. The same draft, media and site protections apply. Use **Suspend idle tabs now** for an immediate pass over up to 12 eligible tabs. Enter exact host names under **Keep active** and click **Apply** to exclude important sites. The default remains **Keep loaded**. The existing timed freeze and unload modes are still available.

Adaptive mode checks Linux MemAvailable every 10 seconds. The time limits are minimum intervals since the last visit. Automatic passes process older background tabs first.

| Available memory | Idle threshold | Recent eligible background tabs kept warm | Maximum per pass |
| --- | ---: | ---: | ---: |
| At least 2 GiB or unknown | 2 minutes | 3 | 3 |
| 1 to under 2 GiB | 30 seconds | 1 | 3 |
| Under 1 GiB | 10 seconds | 0 | 6 |

A moon beside a tab indicates a saved position. The browser requests a freeze, checks whether WebEngine recommends discard, writes the session atomically and asks the engine to release the renderer. A failed save cancels the discard. The same browser data directory used for the sidebar holds the URL, profile reference, scroll position and zoom. No screenshots, form values or JavaScript heap are saved by this feature. It is unavailable in private windows.

Returning to a suspended tab reloads the site. Network availability, authentication, redirects and dynamically loaded content can affect restoration. Scroll restoration is best effort for the same URL and profile. This feature skips pins, favorites, visible or audible pages, pages with the inspector open and many forms and media sessions. Active downloads defer the pass. Protection cannot detect every unsaved app state. Add your editor, meeting and other critical hosts to **Keep active**. Split and Little Window views are outside the adaptive sidebar policy.

## Sidebar transfer and extensions

Open **Settings → Sidebar** to preview and merge an Arc `StorableSidebar.json`, an `Arc Data Export.md`, a Cramarchy sidebar export, Chromium Bookmarks JSON or browser bookmarks HTML. Existing addresses in the same space are skipped. The JSON importer uses saved addresses, collapses nested folders into paths and brings split panes over as individual tabs. Markdown exports combine loose tabs under Favorites. Imported spaces use the main Linux profile. Sign-ins, passwords and cookies stay in their original profiles.

Choose HTML for other browsers, Markdown for text or JSON for Cramarchy. **Export sidebar** writes a portable JSON file with the addresses, names, spaces and folders of open tabs. Move the file between machines and import it to merge sidebars. This transfer is manual.

**Settings → Extensions** can load an unpacked extension for one session or install a folder persistently in the current sidebar profile. Enable and disable choices persist. CRX selection is available but unverified. Use Open to view an action popup. Only load trusted extensions. This build uses the extension APIs available in Qt WebEngine. Chrome Web Store installation and some Chrome APIs, including `chrome.tabs.query`, are unavailable.

## Desktop integration

Run `cmake --install build --prefix ~/.local` to install the launcher entry, icon and executable for the current user. The desktop entry accepts HTTP and HTTPS links. On the session bus, subsequent launches send links to the running window.

Downloads from either pane open a panel with the filename and destination. Choose Save or Cancel. Ctrl+J reopens the list. Quitting during a pending or active transfer requires confirmation.

Site permissions use Qt’s AskEveryTime policy. Prompts show the site and requested access. Dismissing a prompt blocks the request. Hidden tabs and unsupported requests are denied.

## Engine checks

Run the tests as a regular desktop user with a Wayland session. They open temporary windows and use throwaway profiles, local files and a loopback HTTP server.

```sh
QT_QPA_PLATFORM=wayland ctest --test-dir build -V
```

The sidebar test opens the command bar, pins and navigates a tab, groups it in a folder, switches spaces, reopens an archived tab and verifies restoration in a fresh window. The split-view test checks rendered pixels in both panes, keyboard focus, webpage input and isolation of same-origin local storage. A muted VP8 clip exercises video playback, then reports the WebGL renderer. The extension probe loads an unpacked Manifest V3 extension, opens its action popup URL in its profile and reports the outcome of a tab query. A passing probe means that the popup ran and reported a result. On the tested Arch Linux ARM build, the popup reported that `chrome.tabs.query` was unavailable.

The loopback page test checks location denial, a file saved from the main profile and cancellation in the secondary profile.

The portal test uses an isolated D-Bus session and a test file picker to verify export, import and cancellation. The browser tests use the repository’s Arc fixtures, a temporary profile and local pages.

## Upgrading from cra-omarchy

Launch `cramarchy` after closing the old browser. If the old data directory exists and the new one does not, Cramarchy continues using `$XDG_DATA_HOME/cra-omarchy` for the session and WebEngine profiles. Fresh installs use `$XDG_DATA_HOME/cramarchy`. The default data root is `~/.local/share`. If both directories exist, Cramarchy uses the new one and leaves the old one untouched.

The offline comparison is installed under `share/doc/cramarchy/features.html` in the installation prefix. Open it in a browser with JavaScript enabled.
