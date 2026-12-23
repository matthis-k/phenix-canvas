.pragma library

// What is in the sidebar, in order. An entry is a tool id or a group
// {id, name?, tools?, tag?}. The `tools` of a group are entries again, so groups
// can hold groups. A group with a `tag` instead holds every tool that has the
// tag; changing what is in it gives it a list of its own. Ids of tools this
// build does not have are kept, so a smaller build does not lose anything.

function isGroup(entry) { return !!entry && typeof entry === "object" }

// Groups used to follow a category of the catalog, by its id.
const categories = {"phenix.ink.brushes": "brush", "phenix.geometry.tools": "geometry", "phenix.diagram.tools": "diagram",
    "phenix.media": "media", "phenix.navigation.tools": "view"}

function read(entry) {
    if (typeof entry === "string") return entry
    if (!isGroup(entry) || typeof entry.id !== "string") return null
    if (Array.isArray(entry.tools)) return Object.assign({}, entry, {tools: entry.tools.map(read).filter(e => e)})
    const tag = entry.tag || categories[entry.id]
    return tag ? Object.assign({}, entry, {tag}) : null
}

function parse(text) {
    let saved = null
    try { saved = JSON.parse(text) } catch (e) { return null }
    return Array.isArray(saved) ? saved.map(read).filter(e => e) : null
}

// The tag a group follows; none once it has a list of its own.
function tagOf(entry) { return isGroup(entry) && !entry.tools ? entry.tag : "" }

function tagged(tools, tag) { return tools.filter(t => t.tags.includes(tag)) }

// The tags of some tools, each once.
function tagsOf(tools) { return [...new Set([].concat(...tools.map(t => t.tags)))] }

function caption(tag) { return tag.charAt(0).toUpperCase() + tag.slice(1) }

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
function content(group, tools) { return group.tools || onePerFamily(tagged(tools, group.tag)).map(t => t.id) }

function name(entry) { return entry.name || (entry.tag ? caption(entry.tag) : qsTr("Group")) }

// The group with a list of its own; unchanged ones keep following their tag.
function owning(group, list, tools) {
    if (JSON.stringify(list) === JSON.stringify(content(group, tools))) return group
    const next = Object.assign({}, group, group.tag ? {name: name(group)} : {}, {tools: list})
    delete next.tag
    return next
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
        if (e.id === groupId) return owning(e, change(content(e, tools)), tools)
        return e.tools ? Object.assign({}, e, {tools: edited(e.tools, groupId, tools, change)}) : e
    })
}

// What is directly in a group, or in the sidebar itself ("").
function area(entries, groupId, tools) {
    const group = groupId ? find(entries, groupId) : null
    return group ? content(group, tools) : groupId ? [] : entries
}

function toggled(entries, id, groupId, tools) {
    return edited(entries, groupId, tools, list => list.includes(id) ? list.filter(x => x !== id) : list.concat(id))
}

function without(entries, groupId) {
    return entries.filter(e => !isGroup(e) || e.id !== groupId)
        .map(e => e.tools ? Object.assign({}, e, {tools: without(e.tools, groupId)}) : e)
}

// Everything with a tag as one group, or no longer.
function tagToggled(entries, tag, groupId, tools, created) {
    return edited(entries, groupId, tools, list => {
        const rest = list.filter(e => tagOf(e) !== tag)
        return rest.length < list.length ? rest : list.concat({id: created, tag})
    })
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

function joined(list, more) { return list.some(e => key(e) === key(more)) ? list : list.concat(more) }

// An item dropped on another one. `from` and `to` are {inside, key}, with the
// group they are in, or "" for the sidebar. "before" and "after" move it there,
// "into" makes a group of the two with the id `created`, or adds to the group it
// is dropped on. A group that follows a tag keeps its tools, so taking one
// elsewhere only puts it there as well.
function dropped(entries, from, to, where, tools, created) {
    if (from.key === to.key) return entries
    // A tool only shown because it is in use gets its place by dragging it, or
    // by dropping something on it.
    const entry = at => area(entries, at.inside, tools).find(e => key(e) === at.key) ||
        (at.key.startsWith("tool:") ? at.key.slice(5) : null)
    const moving = entry(from), target = entry(to)
    if (!moving || isGroup(moving) && (moving.id === to.inside || find(moving.tools || [], to.inside))) return entries
    const source = from.inside ? find(entries, from.inside) : null
    let next = tagOf(source) && from.inside !== to.inside ? entries
        : edited(entries, from.inside, tools, list => list.filter(e => key(e) !== from.key))
    next = edited(next, to.inside, tools, before => {
        const list = before.filter(e => key(e) !== from.key)
        if (where === "into" && !list.some(e => key(e) === to.key)) list.push(target)
        const at = list.findIndex(e => key(e) === to.key)
        if (where !== "into") list.splice(at < 0 ? list.length : at + (where === "after" ? 1 : 0), 0, moving)
        else if (!isGroup(target)) list[at] = {id: created, name: qsTr("My tools"), tools: [target, moving]}
        else list[at] = owning(target, joined(content(target, tools), moving), tools)
        return list
    })
    // Nothing is left of a group whose last tool went.
    return source && !area(next, from.inside, tools).length ? without(next, from.inside) : next
}

// The same entries as a flat list to drag rows in: a group is its header, its
// content and an "end" row, so dropping above or below the end decides whether
// something belongs to the group.
function rows(entries, tools, inside, depth) {
    const at = {group: inside || "", depth: depth || 0}, out = []
    for (const entry of entries) {
        if (!isGroup(entry)) { out.push(Object.assign({id: at.group + ":" + entry, tool: entry}, at)); continue }
        out.push(Object.assign({id: "group:" + entry.id, header: entry.id}, at),
            ...rows(content(entry, tools), tools, entry.id, at.depth + 1))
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
        if (row.header) open.push({tools: []})
        else if (row.end) {
            const list = open.pop().tools
            open[open.length - 1].tools.push(owning(find(entries, row.end), list, tools))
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
