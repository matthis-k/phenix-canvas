import QtQuick
import QtQuick.Controls

// An area of tools and groups: the sidebar itself, or a group next to it. While
// the Tools panel is open both can be arranged: drop between two items to move,
// on the middle of one to form a group. If an area is too long to show at once,
// a drag along it scrolls, and holding an item or pulling it sideways lifts it.
CanvasScrollView {
    id:rail
    required property var adaptive
    required property DockDrag drag
    // {group, inside, label, items}: which group this is, and the one it is in.
    // Both are empty for the sidebar.
    required property var area
    property string itemPrefix:"dockTool-"
    property real tileWidth:adaptive.touchTarget
    property real tileHeight:56
    property bool compact:true
    readonly property bool arranging:adaptive.toolLibraryOpen
    // Shapes to draw with and to construct with share a group.
    readonly property var modes:arranging?[]:area.modes||[]
    readonly property var items:modes.length>1?area.items.filter(t=>!t.group?.mode||t.group.mode===adaptive.geometryMode):area.items
    // Kept apart from `items`, whose identity changes with every other choice.
    readonly property string shown:area.group
    readonly property bool fits:contentHeight<=height
    readonly property real pitch:tileHeight+tools.spacing
    // A way back out of this group.
    readonly property bool leads:!!area.inside||arranging&&!!area.group
    readonly property real lead:head.visible?head.height+tools.spacing:0
    readonly property var drop:drag.over===rail?drag.drop:null
    // The place between two items that opens up, counted from the first item.
    readonly property int gap:drop?.where==="before"?drop.index:drop?.where==="after"?drop.index+1:-1
    clip:true
    contentWidth:tools.width
    contentHeight:tools.height
    onShownChanged:contentItem.contentY=0
    onItemsChanged:if(drag.from)drag.release(false)
    onArrangingChanged:if(drag.from)drag.release(false)

    function dropAt(scene) {
        const y=rail.mapFromItem(null,scene.x,scene.y).y+contentItem.contentY
        const own=drag.from===rail
        // A group cannot go into itself.
        if(!own&&drag.item.dock.key===area.root)return null
        if(y<lead)return own?{index:-1,where:"out"}:null
        if(!items.length)return {index:0,where:"before"}
        // Measured from the middle of an item: its outer quarters are the places
        // beside it, the rest is the item itself.
        const at=(y-lead)/pitch-.5,index=Math.max(0,Math.min(items.length-1,Math.round(at)))
        if(own&&index===drag.index)return null
        const off=at-index
        if(Math.abs(off)<.25)return {index,where:"into"}
        const slot=off<0?index:index+1
        if(own&&(slot===drag.index||slot===drag.index+1))return null
        return {index,where:off<0?"before":"after"}
    }

    Binding{target:rail.contentItem;property:"flickableDirection";value:Flickable.VerticalFlick}
    // While an item is lifted the rail only follows it near the ends.
    Binding{target:rail.contentItem;property:"interactive";value:!rail.drag.item&&!(rail.arranging&&rail.fits)}
    Timer {
        interval:16;repeat:true;running:rail.drag.over===rail
        onTriggered:{
            const view=rail.contentItem,end=Math.max(0,view.contentHeight-view.height)
            const y=rail.mapFromItem(null,rail.drag.at.x,rail.drag.at.y).y
            const step=y<32?-6:y>view.height-32?6:0
            if(step)view.contentY=Math.max(0,Math.min(end,view.contentY+step))
        }
    }

    Item {
        implicitWidth:tools.width;implicitHeight:tools.height
        Column {
            id:tools
            spacing:2
            Column {
                id:head
                visible:rail.modes.length>1||rail.leads
                spacing:2
                ButtonGroup{id:modeGroup}
                Repeater {
                    model:rail.modes.length>1?rail.modes:[]
                    delegate:Button {
                        required property string modelData
                        objectName:"dockGeometryMode-"+modelData
                        width:rail.tileWidth
                        height:rail.adaptive.touchTarget
                        padding:0
                        text:rail.adaptive.geometryModeLabel(modelData)
                        font.pixelSize:11
                        checkable:true
                        checked:rail.adaptive.geometryMode===modelData
                        ButtonGroup.group:modeGroup
                        onClicked:rail.adaptive.selectGeometryMode(modelData)
                    }
                }
                CanvasRailButton {
                    objectName:rail.leads?"leaveDockGroup":""
                    visible:rail.leads
                    width:rail.tileWidth;height:rail.tileHeight
                    padding:2
                    services:rail.adaptive
                    stackedVariantLabel:true
                    compactRootLabel:rail.compact
                    glyph:rail.adaptive.glyphs.chevronLeft
                    label:rail.area.label
                    Accessible.description:rail.arranging?qsTr("Back. Drop a tool here to take it out of the group.")
                        :qsTr("Back to the outer group")
                    onClicked:rail.arranging?rail.adaptive.arrangeGroup(rail.area.inside):rail.adaptive.leaveDockGroup()
                }
            }
            Repeater {
                model:rail.items
                delegate:DockItemButton {
                    id:tile
                    required property int index
                    readonly property bool lifted:rail.drag.from===rail&&rail.drag.index===index
                    // Lifted by holding; let go in place, a group opens beside the sidebar.
                    property bool held:false
                    property point heldAt
                    function settle(commit) {
                        if(!held)return
                        held=false
                        const at=rail.drag.at,group=modelData.dock.group
                        if(!commit||!lifted||Math.hypot(at.x-heldAt.x,at.y-heldAt.y)>8){rail.drag.release(commit);return}
                        rail.drag.release(false)
                        if(group)Qt.callLater(()=>rail.adaptive.arrangeGroup(opened?rail.area.group:group))
                    }
                    readonly property bool opened:rail.arranging&&!!group&&rail.adaptive.arrangedArea?.root===modelData.dock.key
                    services:rail.adaptive
                    objectName:rail.itemPrefix+modelData.id
                    width:rail.tileWidth
                    implicitHeight:rail.tileHeight
                    compactRootLabel:rail.compact
                    label:rail.area.group&&!modelData.dock.opens?rail.adaptive.familyLabel(modelData):modelData.dock.label
                    // A tool about to become a group already has its mark.
                    hasVariants:group||rail.drop?.where==="into"&&rail.drop.index===index
                    // No tooltips over the item being dragged.
                    hoverEnabled:!rail.arranging
                    onClicked:rail.adaptive.pickDockItem(modelData,false)
                    onPressAndHold:{
                        if(!rail.arranging){rail.adaptive.pickDockItem(modelData,true);return}
                        if(rail.drag.item)return
                        heldAt=tile.mapToItem(null,pressX,pressY)
                        rail.drag.lift(rail,index,heldAt)
                        held=true
                    }
                    PointHandler {
                        onPointChanged:if(tile.held&&active)rail.drag.at=point.scenePosition
                        onCanceled:tile.settle(false)
                        onActiveChanged:if(!active)tile.settle(true)
                    }
                    // Lifted it floats beside the rail; here stays where it came from.
                    opacity:lifted?.25:1
                    transform:Translate {
                        y:tile.index===rail.gap?5:tile.index===rail.gap-1?-5:0
                        Behavior on y{enabled:!!rail.drop;NumberAnimation{duration:90;easing.type:Easing.OutCubic}}
                    }
                    // This group is open in the area beside.
                    Rectangle {
                        visible:tile.opened
                        x:rail.adaptive.dockX>0.5?0:parent.width-width
                        anchors.verticalCenter:parent.verticalCenter
                        width:3;height:parent.height-16;radius:2
                        color:rail.adaptive.uiPrimary
                    }
                    DragHandler {
                        target:null
                        enabled:rail.arranging
                        yAxis.enabled:rail.fits
                        grabPermissions:PointerHandler.CanTakeOverFromItems|PointerHandler.CanTakeOverFromHandlersOfDifferentType
                        onCentroidChanged:if(active&&tile.lifted)rail.drag.at=centroid.scenePosition
                        onGrabChanged:transition=>{
                            if(transition===PointerDevice.GrabExclusive){
                                if(!rail.drag.item)rail.drag.lift(rail,tile.index,centroid.scenePosition)
                            }else if(tile.lifted){
                                if(transition===PointerDevice.CancelGrabExclusive)rail.drag.release(false)
                                else if(transition===PointerDevice.UngrabExclusive)rail.drag.release(true)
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
            y:Math.max(0,rail.lead+rail.gap*rail.pitch-3)
            color:rail.adaptive.uiPrimary
        }
        // Around the item a group is made with, added to, or left through.
        Rectangle {
            objectName:"dockDropGroup"
            visible:["into","out"].includes(rail.drop?.where)
            y:!visible||rail.drop.where==="out"?0:rail.lead+rail.drop.index*rail.pitch
            width:parent.width;height:rail.tileHeight;radius:12
            color:"transparent";border.width:3;border.color:rail.adaptive.uiPrimary
        }
    }
}
