import Glibc

// Inputs are borrowed UTF-8. The caller frees returned strings with free().
@_cdecl("cra_typed_address")
public func typedAddress(_ input: UnsafePointer<CChar>) -> UnsafeMutablePointer<CChar>? {
    let text = String(cString: input)
    guard TypedURL.looksLikeURL(text, filePaths: false) else { return nil }
    return strdup(TypedURL.fromInput(text))
}

@_cdecl("cra_pin_opens_tab")
public func pinOpensTab(_ target: UnsafePointer<CChar>, _ current: UnsafePointer<CChar>) -> Int32 {
    PinnedNavigation.typedURLOpensNewTab(String(cString: target), from: String(cString: current)) ? 1 : 0
}

@_cdecl("cra_clean_url")
public func cleanURL(_ input: UnsafePointer<CChar>) -> UnsafeMutablePointer<CChar>? {
    strdup(CleanURL.withoutTrackers(String(cString: input)))
}

@_cdecl("cra_display_url")
public func displayURL(_ input: UnsafePointer<CChar>) -> UnsafeMutablePointer<CChar>? {
    strdup(ChromePageAddress.display(String(cString: input)))
}

@_cdecl("cra_next_zoom")
public func nextZoom(_ factor: Double, _ direction: Int32) -> Double {
    let level = PageZoomSteps.level(factor: factor)
    guard let next = PageZoomSteps.next(from: level, zoomIn: direction > 0) else { return factor }
    return PageZoomSteps.factor(level: next)
}

@_cdecl("cra_archive_limit")
public func archiveLimit() -> Int32 { Int32(ArchiveLimit.kept) }

@_cdecl("cra_sidebar_width")
public func sidebarWidth(_ width: Double) -> Double { SidebarWidth.clamped(width) }

@_cdecl("cra_favorite_frame")
public func favoriteFrame(_ count: Int32, _ width: Double, _ index: Int32, _ values: UnsafeMutablePointer<Double>) {
    let layout = FavoritesLayout(count: Int(count), width: width)
    let frame = layout.frame(at: Int(index))
    values[0] = frame.minX
    values[1] = frame.minY
    values[2] = frame.width
    values[3] = frame.height
    values[4] = layout.gridHeight
}

@_cdecl("cra_tab_metrics")
public func tabMetrics(_ values: UnsafeMutablePointer<Double>) {
    let size = TabSize.arc
    values[0] = size.rowHeight
    values[1] = size.rowSpacing
    values[2] = size.rowCorner
    values[3] = size.textSize
}

@_cdecl("cra_quote")
public func quote(_ selection: UnsafePointer<CChar>, _ address: UnsafePointer<CChar>) -> UnsafeMutablePointer<CChar>? {
    guard let text = CleanURL.quote(String(cString: selection), url: String(cString: address)) else { return nil }
    return strdup(text)
}

@_cdecl("cra_site_search")
public func siteSearch(_ key: UnsafePointer<CChar>, _ terms: UnsafePointer<CChar>?,
                       _ provider: UnsafePointer<CChar>, _ chat: Int32) -> UnsafeMutablePointer<CChar>? {
    let keyword = String(cString: key)
    let custom = String(cString: provider)
    let site: SiteSearch
    if custom.isEmpty {
        guard let match = SiteSearch.match(keyword, completion: nil, sites: ChatGPTCommandBar.sites(enabled: chat != 0))
            else { return nil }
        site = match
    } else {
        site = SiteSearch(name: keyword, host: keyword, url: custom, color: nil)
    }
    if let terms { return strdup(site.searchURL(String(cString: terms))) }
    return strdup(site.hint)
}
