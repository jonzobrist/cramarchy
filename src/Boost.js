.pragma library

function stylesheet(config) {
    if (!config) return ""
    const filters = []
    if (config.dark) filters.push("invert(1) hue-rotate(180deg)")
    if (config.hue) filters.push("hue-rotate(" + Number(config.hue) + "deg)")
    if (config.contrast !== 100) filters.push("contrast(" + Number(config.contrast) + "%)")
    const family = ["", "sans-serif", "serif", "monospace"][config.font]
    const casing = ["", "uppercase", "lowercase", "capitalize"][config.letterCase]
    const rules = []
    if (filters.length) rules.push("html{filter:" + filters.join(" ") + " !important}")
    if (config.dark) rules.push("img,video,canvas,picture>img{filter:invert(1) hue-rotate(180deg) !important}")
    if (family) rules.push("body,body *{font-family:" + family + " !important}")
    if (casing) rules.push("body,body *{text-transform:" + casing + " !important}")
    if (config.size && config.size !== 100) rules.push("html{font-size:" + Number(config.size) + "% !important}")
    if (config.hide) rules.push(config.hide + "{display:none !important}")
    if (config.css) rules.push(config.css)
    return rules.join("\n")
}

// The CSS is passed as data. A navigation between dispatch and evaluation
// must never apply one origin's style to another page.
function script(origin, config) {
    return "(() => { if (location.origin !== " + JSON.stringify(origin) + ") return;" +
        "globalThis.__cramarchyBoost?.remove();" +
        "const css=" + JSON.stringify(stylesheet(config)) + ";" +
        "if (!css) return; const node=document.createElement('style');" +
        "node.textContent=css; document.documentElement.append(node); globalThis.__cramarchyBoost=node; })()"
}
