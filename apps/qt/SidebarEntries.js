.pragma library

// What is pinned to the sidebar, in order. An entry is a tool id or a group
// {id, name?, tools?}, whose `tools` are entries again, so groups can hold
// groups. A group without its own `tools` shows the catalog group of that id;
// editing it gives it a list of its own. Ids of tools this build does not have
// are kept, so a smaller build does not lose the arrangement.

function isGroup(entry) { return !!entry && typeof entry === "object" }

function valid(entry) {
    return typeof entry === "string" || isGroup(entry) && typeof entry.id === "string" &&
        (entry.tools === undefined || Array.isArray(entry.tools) && entry.tools.every(valid))
}

function parse(text) {
    let saved = null
    try { saved = JSON.parse(text) } catch (e) { return null }
    return Array.isArray(saved) ? saved.filter(valid) : null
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

// The entries in a group.
function content(group, tools) {
    return group.tools || onePerFamily(catalogGroup(group.id, tools)).map(t => t.id)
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

// Every group, outer ones first, with the group it is in ("" for the sidebar).
function groups(entries, inside) {
    return entries.filter(isGroup).reduce((all, group) => all.concat(
        {group, inside: inside || ""}, groups(group.tools || [], group.id)), [])
}

function find(entries, groupId) { return groups(entries).find(g => g.group.id === groupId)?.group || null }

// The entries with the content of one group replaced; "" is the sidebar itself.
function edited(entries, groupId, tools, change) {
    if (!groupId) return change(entries)
    return entries.map(e => {
        if (!isGroup(e)) return e
        if (e.id === groupId) return Object.assign({}, e, {tools: change(content(e, tools))})
        return e.tools ? Object.assign({}, e, {tools: edited(e.tools, groupId, tools, change)}) : e
    })
}

function holds(entries, id, groupId, tools) {
    if (!groupId) return entries.includes(id)
    const group = find(entries, groupId)
    return !!group && content(group, tools).includes(id)
}

function toggled(entries, id, groupId, tools) {
    return edited(entries, groupId, tools, list => list.includes(id) ? list.filter(x => x !== id) : list.concat(id))
}

function without(entries, groupId) {
    return entries.filter(e => !isGroup(e) || e.id !== groupId)
        .map(e => e.tools ? Object.assign({}, e, {tools: without(e.tools, groupId)}) : e)
}

function groupToggled(entries, groupId) {
    return find(entries, groupId) ? without(entries, groupId) : entries.concat({id: groupId})
}

function renamed(entries, groupId, text) {
    return entries.map(e => {
        if (!isGroup(e)) return e
        const next = Object.assign({}, e)
        if (e.tools) next.tools = renamed(e.tools, groupId, text)
        if (e.id !== groupId) return next
        if (text.trim()) next.name = text.trim()
        else delete next.name
        return next
    })
}

function key(entry) { return isGroup(entry) ? "group:" + entry.id : "tool:" + entry }

// `more` added to a list, except for tools that are already in it.
function joined(list, more) { return list.concat(more.filter(e => isGroup(e) || !list.includes(e))) }

// One item dropped on another one in the same group, or in the sidebar itself
// ("" as `inside`); both by key. "before" and "after" move it there, "into"
// makes a group of the two with the id `created`, or adds to the group it is
// dropped on, and "out" moves it behind the group it was in.
function dropped(entries, inside, source, target, where, tools, created) {
    if (source === target) return entries
    if (where === "out") {
        const outer = groups(entries).find(g => g.group.id === inside)
        const moving = outer && content(outer.group, tools).find(e => key(e) === source)
        if (!moving) return entries
        const rest = edited(entries, inside, tools, list => list.filter(e => e !== moving))
        return edited(rest, outer.inside, tools, list => {
            const at = list.findIndex(e => isGroup(e) && e.id === inside)
            const left = list.filter((e, i) => e !== moving && (i !== at || list[at].tools.length))
            left.splice(at + 1 - (list.length - left.length), 0, moving)
            return left
        })
    }
    return edited(entries, inside, tools, before => {
        const list = before.slice()
        // A tool that is only shown because it is in use gets pinned by
        // dragging it or by dropping something on it.
        const pin = id => { if (id.startsWith("tool:") && !list.some(e => key(e) === id)) list.push(id.slice(5)) }
        pin(source)
        if (where === "into") pin(target)
        const moving = list.find(e => key(e) === source)
        if (!moving) return before
        list.splice(list.indexOf(moving), 1)
        const at = list.findIndex(e => key(e) === target)
        if (where !== "into") list.splice(at < 0 ? list.length : at + (where === "after" ? 1 : 0), 0, moving)
        else if (at < 0) return before
        else if (!isGroup(list[at])) list[at] = {id: created, name: qsTr("My tools"), tools: [list[at], moving]}
        else if (!content(list[at], tools).includes(moving))
            list[at] = Object.assign({}, list[at], {tools: joined(content(list[at], tools), [moving])})
        return list
    })
}

// The same entries as a flat list to drag rows in: a group is its header, its
// content and an "end" row, so dropping above or below the end decides whether
// something belongs to the group.
function rows(entries, tools, inside, depth) {
    const at = {group: inside || "", depth: depth || 0}, out = []
    for (const entry of entries) {
        if (!isGroup(entry)) { out.push(Object.assign({id: at.group + ":" + entry, tool: entry}, at)); continue }
        out.push(Object.assign({id: "group:" + entry.id, header: entry.id}, at))
        for (const row of rows(content(entry, tools), tools, entry.id, at.depth + 1)) out.push(row)
        out.push({id: "end:" + entry.id, end: entry.id, group: entry.id, depth: at.depth + 1})
    }
    return out
}

function moved(entries, from, to, tools) {
    const list = rows(entries, tools), row = list[from], over = list[to]
    if (!row || !over || row.end) return entries
    const last = row.header ? list.findIndex(r => r.end === row.header) : from
    if (to >= from && to <= last) return entries
    const rest = list.filter((r, i) => i < from || i > last)
    rest.splice(rest.indexOf(over) + (to > from ? 1 : 0), 0, ...list.slice(from, last + 1))
    return fromRows(rest, entries, tools, row)
}

function fromRows(list, entries, tools, kept) {
    const open = [{tools: []}]
    for (const row of list) {
        const target = open[open.length - 1].tools
        if (row.header) open.push(Object.assign({}, find(entries, row.header), {tools: []}))
        else if (row.end) {
            const group = open.pop(), before = find(entries, row.end)
            // Untouched catalog groups keep following the catalog.
            const same = !before.tools && JSON.stringify(content(before, tools)) === JSON.stringify(group.tools)
            open[open.length - 1].tools.push(same ? before : group)
        } else {
            // A tool dropped where it already is replaces the older place.
            const at = target.indexOf(row.tool)
            if (at >= 0 && row !== kept) continue
            if (at >= 0) target.splice(at, 1)
            target.push(row.tool)
        }
    }
    return open[0].tools
}
