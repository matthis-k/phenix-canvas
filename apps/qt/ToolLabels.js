.pragma library

function group(tool) {
    return tool.group?.compact_label || tool.group?.label || ""
}

function local(tool, label) {
    label = String(label || "").trim()
    if (!tool.group) return label
    const prefixes = [tool.group.label, tool.group.compact_label]
    // Older guide descriptors are also used as search aliases. They do
    // not need a verb on a surface that already identifies the group.
    if (tool.group.id === "canvas.construction.references")
        prefixes.push("Construction", "Construct")
    const lower = label.toLowerCase()
    for (const prefix of prefixes) {
        if (!prefix) continue
        if (!lower.startsWith(String(prefix).toLowerCase())) continue
        const rest = label.slice(prefix.length)
        if (!/^(\s|[:\/·–—])/.test(rest)) continue
        const tail = rest.replace(/^[\s:\/·–—]+/, "")
        if (tail) return tail.charAt(0).toUpperCase() + tail.slice(1)
    }
    return label
}

function name(tool) {
    return local(tool, tool.browse_label || tool.label)
}

function family(tool) {
    return local(tool, tool.variant?.family_label || tool.browse_label || tool.label)
}

function qualified(tool, label) {
    const category = group(tool)
    if (!category || category.toLowerCase() === label.toLowerCase()) return label
    return category + " / " + label
}

function normalized(text) {
    return String(text || "").toLowerCase().trim().replace(/[\s/·]+/g, " ")
}

function matches(tool, query) {
    const term = normalized(query)
    const category = group(tool)
    const child = name(tool)
    const full = tool.group?.label || ""
    return [tool.label, category, full, tool.variant?.label, tool.variant?.primary === tool.id ? family(tool) : "", child,
            qualified(tool, child), child + " " + category, full + " " + child,
            tool.label + " " + full]
           .some(value => normalized(value).includes(term))
}
