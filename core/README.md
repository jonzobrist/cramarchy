# CraCore on Linux ARM64

Cramarchy 1.3.1 compiles twelve files and one extracted enum from [CraCore](../third_party/cra/Packages/CraCore/Sources/CraCore) at revision 1f1e0bea. The build leaves the Swift sources and Apple targets untouched. Qt handles rendering, windows, storage, the sidebar and import. The [file inventory](portability.csv) lists every source and separates actual use from compiler experiments.

## What runs in the browser

| Swift source | Integration |
| --- | --- |
| TypedURL | Classifies address bar and command bar input. Localhost and IPv4 get HTTP, domains get HTTPS, and decimals such as 3.14 are searches. |
| ChromePageAddress and IDNDisplay | Format international domain names for display. Qt keeps encoded URLs for navigation and persistence. |
| PinnedNavigation | When typing an address on a pin, a host change opens a Today tab. The right pane remains independent. |
| CleanURL | Ctrl+Shift+C copies a web link without known tracker keys. Navigation and history keep the original URL. |
| PageZoomSteps | Ctrl+= and Ctrl+− now use Chromium presets from 25% to 500%. |
| SidebarWidth | Clamps the draggable sidebar width. |
| SidebarDensity and FavoritesLayout | Compute tab metrics and favorite frames. CMake substitutes Foundation for CoreGraphics in build copies of these two files. |
| SiteSearch, ChatGPTCommandBar and SearchEngine from SidebarModel | Match Tab shortcuts, format scoped searches and offer optional ChatGPT search. The build extracts the enum with search-engine.sh. |
| ArchiveLimit | Manual and automatic archiving retain the newest 10,000 entries across spaces. |

[Bridge.swift](Bridge.swift) exposes a C ABI to [cracore.h](../src/cracore.h) and [session.h](../src/session.h). Strings are borrowed on input and freed by the caller on return. Qt validates final destinations and limits web navigation to HTTP and HTTPS. It also handles bracketed IPv6 and bare domain queries and fragments. Cra's file navigation, custom pages and mobile features are outside this integration.

## Audit results

Measured with Swift 6.1.2 for aarch64-unknown-linux-gnu in Swift 5 language mode on Arch Linux ARM. A whole-module check of all 682 files stopped at the unavailable CoreGraphics module in AgentMarks.swift. The audit found 138 files importing CoreGraphics, including a conditional import in AskOnPage.swift, and two importing Darwin.

| Experiment | Files type-checked together | Files excluded |
| --- | ---: | ---: |
| Unchanged sources | 397 | 285 |
| Substitute Foundation for CoreGraphics in temporary copies | 506 | 176 |

The build uses ten unchanged sources, two with Foundation imports and the SearchEngine enum. The audit’s exclusion columns reflect the original batch experiment. The second adds 109 files, including sources using geometry types available through Foundation. These are conservative results. Each pass drops files with compiler errors and retries until the remaining set passes together. Dropping one declaration can exclude many callers. Excluded files may need a dependency restored, a small edit or a platform implementation. A type check establishes neither linking nor runtime behavior.

The next useful work is to isolate CalendarPreview's NSDataDetector and the crash-report choice used by SidebarModel. Removing those declarations from the experiment breaks AppSettings and SidebarDocument, which in turn excludes ArcDataExport and sidebar operations. Other obstacles include CGPath drawing, NSData compression, RelativeDateTimeFormatter, Darwin directory entries and file coordination. Keep rendering in Qt and introduce small platform adapters before attempting to share the full sidebar model. Test any future persistence changes against copies of existing sessions.

## Reproduction

Use a Swift toolchain with the Linux static standard library and LLD on PATH. The official Ubuntu 22.04 ARM64 Swift 6.1.2 toolchain used here needed ncurses 6 compatibility and libxml2-legacy for SwiftPM on Arch. CMake also uses llvm-objcopy for the older toolchain's ARM metadata. The runtime ships inside libCramarchyCore.so. End users do not need Swift installed.

From the checkout root, run the following in a Swift development environment.

```sh
python3 core/audit.py /path/to/full/cra
core/test-upstream.sh
cmake -S . -B build
cmake --build build -j4
QT_QPA_PLATFORM=wayland ctest --test-dir build --output-on-failure
```

The optional audit needs a separate full checkout at the pinned revision. It rewrites portability.csv. The test script stages upstream tests in a temporary Swift package, adds LittleAddress and SidebarAddressEdit as test dependencies and omits four MobileSuggestions assertions that require the iPhone graph. Only the compact favorites suite in SidebarDensityTests is independent of the wider settings model and included here. The ChatGPT settings assertion requiring AppSettings is omitted. All 64 selected Swift tests passed. Both Qt suites passed three consecutive runs under isolated headless Sway. Set CRAMARCHY_TEST_CLIPBOARD=1 only in an isolated compositor to include an actual clipboard write and read. The package was also launched with temporary fresh and legacy sessions, external URL forwarding and a separate private window.
