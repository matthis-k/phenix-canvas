import QtQuick
import "SidebarLayout.js" as SidebarLayout

QtObject {
    id: navigation
    required property real capacity
    required property var layouts
    property string branch: ""
    property var remembered: ({})
    property real span: 0
    property real snapWidth: 0
    property real dragSpan: 0
    property bool resizing: false
    readonly property var presentation: SidebarLayout.fitting(layouts, Math.min(capacity, Math.max(0, span)))
    // Reveal only complete layouts. The snap indicator may predict the
    // next layout on a flick without exposing it before it fits.
    readonly property var dragPresentation: SidebarLayout.fitting(layouts, Math.min(capacity, Math.max(0, dragSpan)))
    signal branchRemembered(var branches)

    function branchState(key) { return remembered[key] || ({tool:""}) }
    function remember(key, state) {
        const next = Object.assign({}, remembered)
        next[key] = state
        remembered = next
        branchRemembered(next)
    }
    function resizeTo(width) { span = Math.max(0, Math.min(capacity, width)) }
    function begin() {
        dragSpan = presentation.minimum
        snapWidth = dragSpan
        resizing = true
    }
    function preview(width, velocity) {
        dragSpan = width
        snapWidth = SidebarLayout.settled(layouts, width, velocity, capacity)
    }
    function settle(width, velocity) {
        preview(width, velocity)
        span = snapWidth
        resizing = false
        return span
    }
    function request(mode) {
        const layout = layouts.find(entry => entry.mode === mode)
        if (layout) resizeTo(layout.minimum)
    }
    function selectFamily(key, close, railWidth) {
        branch = close ? "" : key
        resizeTo(close ? 0 : railWidth)
    }
    function selectRoot(key, hasMenu) {
        branch = key
        resizeTo(0)
        if (hasMenu) request("quick")
    }
    function selectMember(key, hasMenu, keepFull) {
        branch = key
        request(hasMenu ? (keepFull ? "full" : "quick") : "family")
    }
    function toggleSettings(key, fold, familyInset) {
        branch = key
        if (fold) resizeTo(familyInset)
        else request("quick")
    }
    function followTool(key, previousMode, hasMenu, familyInset) {
        if (branch) branch = key
        if (previousMode === "full" || previousMode === "quick") {
            if (hasMenu) request(previousMode)
            else resizeTo(familyInset)
        }
    }
}
