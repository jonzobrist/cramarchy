# Third-party notices

Cramarchy is an independent project. Arc, Cra and Omarchy are references to the respective projects. The Cramarchy icon was drawn for this repository.

- [Cra](https://github.com/VictorKildahl/cra) by Victor Kildahl provides selected Swift sources, Swift tests and two sidebar fixtures under the [MIT license](third_party/cra/LICENSE). The [full source revision](third_party/cra/REVISION) and [checksums](third_party/cra/SHA256SUMS) travel with the source. The app links the subset in [core/sources.txt](core/sources.txt) and the SearchEngine enum extracted from SidebarModel. Other vendored sources support tests.
- The Omarchy starter and theme code include material by David Heinemeier Hansson and contributors. See [the scaffold notice](LICENSE.scaffold).
- The Swift runtime is linked into libCramarchyCore. See [the runtime license](core/LICENSE.swift-runtime).
- Qt 6, Qt WebEngine including Chromium, libxml2 and their dependencies come from the system. No copies of those packages are distributed in this source tree. Check runtime notices, codec availability and license obligations when preparing binaries for another distribution.
