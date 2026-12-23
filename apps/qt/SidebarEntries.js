.pragma library

// What is pinned to the sidebar, in order. An entry is a tool id or a group
// {id, name?, tools?}. A group without its own `tools` shows the catalog group
// of that id; editing it gives it a list of its own. Ids of tools this build
// does not have are kept, so a smaller build does not lose the arrangement.

function isGroup(entry) { return !!entry && typeof entry === "object" }

function parse(text) {
    let saved = null
    try { saved = JSON.parse(text) } catch (e) { return null }
    if (!Array.isArray(saved)) return null
    return saved.filter(e => typeof e === "string" ||
        (isGroup(e) && typeof e.id === "string" && (e.tools === undefined || Array.isArray(e.tools))))
}

function catalogGroup(id, tools) { return tools.filter(t => t.gesture && t.group?.id === id) }

// One tool per family of variants, for groups that nobody put together by hand.
function onePerFamily(tools) {
    const seen = new Set()
    return tools.filter(t => {
        const family = t.variant?.family
        if (!family) return true
        if (seen.has(family)) return false
        seen.add(family)
        return true
    })
}

function toolIds(entry, tools) {
    if (!isGroup(entry)) return [entry]
    return entry.tools || onePerFamily(catalogGroup(entry.id, tools)).map(t => t.id)
}

function name(entry, tools) {
    if (entry.name) return entry.name
    const group = tools.find(t => t.group?.id === entry.id)?.group
    return group?.compact_label || group?.label || qsTr("Group")
}

// Pins used to be tool ids only, and a tool of a group stood for all of it.
function fromPins(pins, tools) {
    const entries = []
    for (const id of pins) {
        const tool = tools.find(t => t.id === id)
        const whole = tool?.gesture && tool.group && (!tool.variant || tool.default_pin) &&
            onePerFamily(catalogGroup(tool.group.id, tools)).length > 1
        if (!whole) entries.push(id)
        else if (!entries.some(e => isGroup(e) && e.id === tool.group.id)) entries.push({id: tool.group.id})
    }
    return entries
}

function find(entries, groupId) { return entries.find(e => isGroup(e) && e.id === groupId) }

// With no group id these work on the sidebar itself.
function holds(entries, id, groupId, tools) {
    if (!groupId) return entries.includes(id)
    const group = find(entries, groupId)
    return !!group && toolIds(group, tools).includes(id)
}

function toggled(entries, id, groupId, tools) {
    const flip = list => list.includes(id) ? list.filter(x => x !== id) : list.concat(id)
    if (!groupId) return flip(entries)
    return entries.map(e => isGroup(e) && e.id === groupId
        ? Object.assign({}, e, {tools: flip(toolIds(e, tools))}) : e)
}

function groupToggled(entries, groupId) {
    return find(entries, groupId) ? entries.filter(e => !isGroup(e) || e.id !== groupId)
        : entries.concat({id: groupId})
}

function renamed(entries, groupId, text) {
    return entries.map(e => {
        if (!isGroup(e) || e.id !== groupId) return e
        const next = Object.assign({}, e)
        if (text.trim()) next.name = text.trim()
        else delete next.name
        return next
    })
}

// The same entries as a flat list to drag rows in: a group is its header, its
// tools and an "end" row, so dropping above or below the end decides whether a
// tool belongs to the group.
function rows(entries, tools) {
    const out = []
    for (const entry of entries) {
        if (!isGroup(entry)) { out.push({id: "tool:" + entry, tool: entry, group: ""}); continue }
        out.push({id: "group:" + entry.id, header: entry.id})
        for (const id of toolIds(entry, tools)) out.push({id: entry.id + ":" + id, tool: id, group: entry.id})
        out.push({id: "end:" + entry.id, end: entry.id})
    }
    return out
}

function moved(entries, from, to, tools) {
    const list = rows(entries, tools)
    const row = list[from]
    if (!row || row.end || from === to) return entries
    if (row.header) {
        const inside = r => r.header === row.header || r.group === row.header || r.end === row.header
        const rest = list.filter(r => !inside(r))
        // Groups do not nest: a drop inside another one lands past it.
        const over = list[to]
        if (inside(over)) return entries
        const outer = over.header || over.group || over.end
        const at = to > from ? r => r.id === (outer ? "end:" + outer : over.id)
            : r => r.id === (outer ? "group:" + outer : over.id)
        rest.splice(rest.findIndex(at) + (to > from ? 1 : 0), 0, ...list.filter(inside))
        return fromRows(rest, entries, tools)
    }
    list.splice(from, 1)
    list.splice(to, 0, row)
    return fromRows(list, entries, tools, row)
}

function fromRows(list, entries, tools, kept) {
    const out = []
    let group = null
    for (const row of list) {
        if (row.header) group = Object.assign({}, find(entries, row.header), {tools: []})
        else if (row.end) {
            const before = find(entries, row.end)
            // Untouched catalog groups keep following the catalog.
            out.push(!before.tools && JSON.stringify(toolIds(before, tools)) === JSON.stringify(group.tools)
                ? before : group)
            group = null
        } else {
            // A tool dropped where it already is replaces the older place.
            const target = group ? group.tools : out
            const at = target.indexOf(row.tool)
            if (at >= 0 && row !== kept) continue
            if (at >= 0) target.splice(at, 1)
            target.push(row.tool)
        }
    }
    return out
}
