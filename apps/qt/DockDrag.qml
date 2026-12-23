import QtQuick

// An item carried between the areas of the sidebar, and what letting go would do.
QtObject {
    id:drag
    required property var services
    // The areas, each a PinnedToolRail. Naming that type here would be a cycle,
    // which Qt before 6.11 does not load.
    required property var rails
    property var from:null
    property int index:-1
    // Where the pointer is in the scene.
    property point at:Qt.point(0,0)
    readonly property var item:from?.items[index]||null
    // Beside the sidebar the nearest area still counts.
    readonly property var over:{
        if(!item)return null
        const away=rail=>Math.abs(rail.mapToItem(null,rail.width/2,0).x-at.x)
        return rails.filter(rail=>rail.visible).sort((a,b)=>away(a)-away(b))[0]
    }
    // {index, where} with "before", "after", "into" or "out".
    readonly property var drop:over?over.dropAt(at):null
    readonly property var target:drop?.index>=0?over.items[drop.index]||null:null
    function lift(rail,tile,scene) { at=scene;index=tile;from=rail }
    function release(commit) {
        if(!item)return
        const source={inside:from.area.group,key:item.dock.key},where=drop?.where
        // Out of a group is behind it, in the area the group is in.
        const to=where==="out"?{inside:over.area.inside,key:"group:"+over.area.group}:{inside:over.area.group,key:target?.dock.key||""}
        from=null
        // The delegates are replaced, so let the pointer event end first.
        if(commit&&where)Qt.callLater(()=>drag.services.dropDockItem(source,to,where==="out"?"after":where))
    }
}
