pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: presenter
    required property var services
    required property var chrome
    property var rows: []
    // Qt drops offscreen views and recreates them when their controls fit.
    // Keep only dirty, in-session source edits, scoped to the notebook/page.
    readonly property var sources: new Map()
    property string notebook: ""
    function draftFor(frame) {
        return sources.get(frame.context)?.get(String(frame.id))
    }
    function saveDraft(frame, value) {
        if (!frame || frame.context !== services.extensionContextKey()) return
        const context = frame.context
        const key = String(frame.id)
        let drafts = sources.get(context)
        if (!value) {
            drafts?.delete(key)
            if (drafts?.size === 0) sources.delete(context)
            return
        }
        if (!drafts) {
            drafts = new Map()
            sources.set(context,drafts)
        }
        drafts.set(key,value)
    }
    function refresh() {
        const context = services.extensionContextKey()
        const generation = context.split("/")[0]
        if (generation !== notebook) {
            sources.clear()
            notebook = generation
        }
        rows = (services.frameRows("phenix.diagram.mermaid-frame") || [])
            .map(row => Object.assign({},row,{rect:row.payload.rect}))
        const drafts = sources.get(context)
        if (drafts) {
            const ids = new Set(rows.map(row => String(row.id)))
            for (const id of drafts.keys()) if (!ids.has(id)) drafts.delete(id)
            if (!drafts.size) sources.delete(context)
        }
    }
    Component.onCompleted: refresh()
    Connections {
        target: presenter.services
        function onExtensionSceneChanged() { presenter.refresh() }
    }
    readonly property var providers: [{id:"phenix.diagram.mermaid-frame",rows:rows,
        component:Qt.resolvedUrl("MermaidFrameView.qml"),minSize:_=>[170,114],
        initialProperties:()=>({ services:presenter.services,
            loadDraft:(frame)=>presenter.draftFor(frame),
            storeDraft:(frame,value)=>presenter.saveDraft(frame,value),
            surfaceColor:Qt.binding(()=>presenter.chrome.surface),
            textColor:Qt.binding(()=>presenter.chrome.text) })}]
    readonly property var indexTypes:[{id:"phenix.diagram.mermaid-frame",label:qsTr("Mermaid")} ]
    readonly property var actions: [{id:"newMermaidFrame",order:50,shortLabel:qsTr("Mermaid"),label:qsTr("Mermaid frame"),
        contextLabel:qsTr("Insert Mermaid diagram")}]
    function invokeAction(id, area, point) {
        if (id !== "newMermaidFrame") return false
        const available=area||chrome.viewArea
        const at=point || (available ? {x:available.x+24,y:available.y+64} : {x:100,y:100})
        return services.actionResult("phenix.diagram.edit",{action:"frame_create",screen:at,
            source:"flowchart LR\n    A[Start] --> B[Next]\n"}).ok
    }
    function clipboardChoices(snapshot) {
        if (snapshot.hasUrls && !snapshot.url.toString()) return null
        const source = MermaidClipboard.source(snapshot.text, snapshot.url)
        return source ? {choices:[{label:qsTr("Paste as diagram"),input:{action:"frame_create",source:source}}],
            plainText:snapshot.hasUrls ? source : ""} : null
    }
    function invokeClipboard(input, point) {
        return services.actionResult("phenix.diagram.edit", Object.assign({},input,{screen:{x:point.x,y:point.y}}))
    }
}
