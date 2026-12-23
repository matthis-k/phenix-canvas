import QtQuick

// The pinned tools and groups. While the Tools panel is open they can be
// dragged: between two items to move, onto the middle of one to form a group.
// If they do not all fit, a drag scrolls and holding an item lifts it first.
// Holding a group then shows its content here, to arrange it the same way; its
// first tile leads back, and takes what is dropped on it out of the group.
CanvasScrollView {
    id:rail
    required property var adaptive
    objectName:"pinnedToolRail"
    readonly property bool arranging:adaptive.toolLibraryOpen
    readonly property var inside:arranging?adaptive.arrangedItem:null
    readonly property var items:inside?inside.dock.items:adaptive.dockTools()
    readonly property int lead:inside?1:0
    readonly property bool fits:contentHeight<=height
    onInsideChanged:contentItem.contentY=0
    readonly property real tileHeight:56
    readonly property real pitch:tileHeight+tools.spacing
    clip:true
    contentWidth:tools.width
    contentHeight:tools.height

    property int source:-1
    property real pointerY:0
    readonly property var lifted:items[source]||null
    // What a release would do: {index, where} with "before", "after", "into" or "out".
    readonly property var drop:source<0?null:dropAt(pointerY+contentItem.contentY)
    readonly property var target:drop?.index>=0?items[drop.index]:null
    // The place between two items that opens up, counted from the first item.
    readonly property int gap:drop?.where==="before"?drop.index:drop?.where==="after"?drop.index+1:-1
    function dropAt(y) {
        // Measured from the middle of an item: its outer quarters are the places
        // beside it, the rest is the item itself.
        const at=y/pitch-lead-.5,index=Math.max(-lead,Math.min(items.length-1,Math.round(at)))
        if(index===source)return null
        if(index<0)return {index,where:"out"}
        const off=at-index
        if(Math.abs(off)<.25)return {index,where:"into"}
        const slot=off<0?index:index+1
        if(slot===source||slot===source+1)return null
        return {index,where:off<0?"before":"after"}
    }
    function lift(index,y) { pointerY=y;source=index }
    function release(commit) {
        if(source<0)return
        const from=lifted,to=target,where=drop?.where
        source=-1
        // The delegates are replaced, so let the pointer event end first.
        if(commit&&from&&where)Qt.callLater(()=>rail.adaptive.dropDockItem(from.dock.key,to?.dock.key||"",where))
    }
    onItemsChanged:source=-1
    onArrangingChanged:source=-1

    Binding{target:rail.contentItem;property:"flickableDirection";value:Flickable.VerticalFlick}
    // While an item is lifted the rail only follows it near the ends.
    Binding{target:rail.contentItem;property:"interactive";value:rail.source<0&&!(rail.arranging&&rail.fits)}
    Timer {
        interval:16;repeat:true;running:rail.source>=0
        onTriggered:{
            const view=rail.contentItem,end=Math.max(0,view.contentHeight-view.height)
            const step=rail.pointerY<32?-6:rail.pointerY>view.height-32?6:0
            if(step)view.contentY=Math.max(0,Math.min(end,view.contentY+step))
        }
    }

    Item {
        implicitWidth:tools.width;implicitHeight:tools.height
        Column {
            id:tools
            spacing:2
            CanvasRailButton {
                objectName:"leaveArrangedGroup"
                visible:!!rail.inside
                services:rail.adaptive
                glyph:rail.adaptive.glyphs.chevronLeft
                label:rail.inside?.dock.label||""
                padding:2
                stackedVariantLabel:true
                compactRootLabel:true
                implicitHeight:rail.tileHeight
                Accessible.description:qsTr("Back. Drop a tool here to take it out of the group.")
                onClicked:rail.adaptive.arrangeGroup(rail.inside.dock.inside)
            }
            Repeater {
                model:rail.items
                delegate:DockItemButton {
                    id:tile
                    required property int index
                    readonly property bool lifted:rail.source===index
                    // Lifted by holding; let go in place, a group shows its content.
                    property bool held:false
                    property real heldAt:0
                    function settle(commit) {
                        if(!held)return
                        held=false
                        const group=modelData.dock.group
                        if(!commit||!lifted||Math.abs(rail.pointerY-heldAt)>8){rail.release(commit);return}
                        rail.release(false)
                        if(group)Qt.callLater(()=>rail.adaptive.arrangeGroup(group))
                    }
                    services:rail.adaptive
                    objectName:"dockTool-"+modelData.id
                    compactRootLabel:true
                    implicitHeight:rail.tileHeight
                    // A tool about to become a group already has its mark.
                    hasVariants:group||rail.drop?.where==="into"&&rail.drop.index===index
                    // No tooltips over the item being dragged.
                    hoverEnabled:!rail.arranging
                    onClicked:rail.adaptive.pickDockItem(modelData,false)
                    onPressAndHold:{
                        if(!rail.arranging){rail.adaptive.pickDockItem(modelData,true);return}
                        if(rail.source>=0)return
                        heldAt=tile.mapToItem(rail,pressX,pressY).y
                        rail.lift(index,heldAt)
                        held=true
                    }
                    PointHandler {
                        onPointChanged:if(tile.held&&active)
                            rail.pointerY=rail.mapFromItem(null,point.scenePosition.x,point.scenePosition.y).y
                        onCanceled:tile.settle(false)
                        onActiveChanged:if(!active)tile.settle(true)
                    }
                    // Lifted it floats beside the rail; here stays where it came from.
                    opacity:lifted?.25:1
                    transform:Translate {
                        y:tile.index===rail.gap?5:tile.index===rail.gap-1?-5:0
                        Behavior on y{enabled:rail.source>=0;NumberAnimation{duration:90;easing.type:Easing.OutCubic}}
                    }
                    DragHandler {
                        id:drag
                        target:null
                        enabled:rail.arranging&&rail.fits
                        xAxis.enabled:false
                        grabPermissions:PointerHandler.CanTakeOverFromItems|PointerHandler.CanTakeOverFromHandlersOfDifferentType
                        function at(position) { return rail.mapFromItem(null,position.x,position.y).y }
                        onCentroidChanged:if(active&&tile.lifted)rail.pointerY=at(centroid.scenePosition)
                        onGrabChanged:transition=>{
                            if(transition===PointerDevice.GrabExclusive){
                                if(rail.source<0)rail.lift(tile.index,at(centroid.scenePosition))
                            }else if(tile.lifted){
                                if(transition===PointerDevice.CancelGrabExclusive)rail.release(false)
                                else if(transition===PointerDevice.UngrabExclusive)rail.release(true)
                            }
                        }
                    }
                }
            }
        }
        Rectangle {
            objectName:"dockDropLine"
            visible:rail.gap>=0
            x:4;width:parent.width-8;height:4;radius:2
            y:Math.max(0,(rail.gap+rail.lead)*rail.pitch-3)
            color:rail.adaptive.uiPrimary
        }
        // Around the item a group is made with, added to, or left through.
        Rectangle {
            objectName:"dockDropGroup"
            visible:["into","out"].includes(rail.drop?.where)
            y:visible?(rail.drop.index+rail.lead)*rail.pitch:0
            width:parent.width;height:rail.tileHeight;radius:12
            color:"transparent";border.width:3;border.color:rail.adaptive.uiPrimary
        }
    }
}
