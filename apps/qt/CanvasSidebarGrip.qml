import QtQuick
import QtQuick.Controls
import "SidebarLayout.js" as SidebarLayout

// Navigation taps do not own resize gestures. The dedicated grip owns
// its pointer from press through lift (including outside its hit target).
MouseArea {
    required property var adaptive
    property Item compactAngleControl: null
    id:grip
    property int polarity:1
    property string action:"Resize sidebar"
    property real startWidth:0
    property real startX:0
    property real startY:0
    property double pressTime:0
    property bool moved:false
    property var samples:[]
    property real lastX:0
    property real floorWidth:0
    property bool canvasEdge:false
    // Once motion expires, a paused release falls back to the fitting stop.
    Timer {
        id:stopMotion
        interval:SidebarLayout.motionTimeout
        onTriggered:if(grip.tracking)grip.preview(grip.lastX,0)
    }
    // Position the ink independently from the wider input target.
    // Inner grips straddle their seam; the outer grip touches the canvas border.
    property real markerAnchor:0.5
    property color tint:grip.adaptive.uiFocus
    function pointerX(localX,localY) {
        return polarity*grip.adaptive.dockInward(mapToItem(grip.adaptive.contentItem,localX,localY).x)
    }
    function sample(x,time) {
        if(x===lastX)return
        samples=samples.filter(p=>time-p.time<=120).concat([{x:x,time:time}])
        lastX=x
    }
    height:56;width:22
    // Edge grips cross the center of the dock. A compact dial needs both
    // sides of its circle; give the dial's hit surface priority at overlap.
    containmentMask:QtObject {
        function contains(point: point): bool {
            if(point.x<0||point.x>=grip.width||point.y<0||point.y>=grip.height)return false
            if(grip.canvasEdge)return true
            const dial=grip.compactAngleControl
            if(!dial||!dial.visible)return true
            const p=dial.mapFromItem(grip,point.x,point.y)
            return p.x<0||p.x>=dial.width||p.y<0||p.y>=dial.height
        }
    }
    hoverEnabled:true
    preventStealing:true
    cursorShape:Qt.SplitHCursor
    activeFocusOnTab:true
    Accessible.role:Accessible.Slider
    Accessible.name:action
    readonly property var tapTarget:canvasEdge && !adaptive.sidebarUtility ? adjacent(1) || adjacent(-1) : null
    readonly property string tapHint:tapTarget
        ? qsTr("Tap for %1. Drag to resize.").arg(SidebarLayout.caption(tapTarget,adaptive.sidebarLayouts))
        : qsTr("Drag to resize.")
    Accessible.description:tapHint+" "+qsTr("Use arrow keys to step between layouts.")
    Accessible.onIncreaseAction:step(1)
    Accessible.onDecreaseAction:step(-1)
    Accessible.onPressAction:activate()
    ToolTip.text:tapHint
    ToolTip.visible:Qt.platform.os!=="android" && containsMouse && !adaptive.sidebarResizing
    ToolTip.delay:500
    Keys.onSpacePressed:event=>{event.accepted=activate()}
    Keys.onReturnPressed:event=>{event.accepted=activate()}
    Keys.onLeftPressed:step(grip.adaptive.dockInward(-1)*polarity)
    Keys.onRightPressed:step(grip.adaptive.dockInward(1)*polarity)
    Keys.onEscapePressed:event=>{if(tracking)cancel();else event.accepted=false}
    function adjacent(direction){
        return SidebarLayout.adjacent(adaptive.sidebarLayouts,adaptive.sidebarExtent,direction,floorWidth,adaptive.sidebarCapacity)
    }
    function activate(){
        if(!tapTarget||adaptive.sidebarResizing)return false
        adaptive.resizeSidebar(tapTarget.minimum)
        return true
    }
    function step(direction){
        if(adaptive.sidebarResizing)return
        const next=adjacent(direction)
        if(!next)return
        if(next.minimum===0)adaptive.closeSidebarUtility()
        adaptive.resizeSidebar(next.minimum)
    }
    property bool tracking:false
    function begin(localX,localY){
        if(grip.adaptive.sidebarResizing)return
        forceActiveFocus()
        startWidth=grip.adaptive.sidebarExtent
        startX=pointerX(localX,localY)
        startY=localY
        pressTime=Date.now()
        moved=false
        lastX=startX
        samples=[{x:startX,time:pressTime}]
        tracking=true
        grip.adaptive.beginResize()
    }
    function requestedWidth(x) {
        return Math.max(floorWidth,startWidth+x-startX)
    }
    function preview(x,velocity) {
        grip.adaptive.previewResize(requestedWidth(x),velocity)
    }
    function crossedThreshold(x,y) {
        return Math.hypot(x-startX,y-startY)>=Qt.styleHints.startDragDistance
    }
    function advance(localX,localY){
        if(!tracking)return
        const x=pointerX(localX,localY)
        if(!moved && crossedThreshold(x,localY))moved=true
        if(x===lastX)return
        const now=Date.now()
        sample(x,now)
        // Do not change the live layout on ordinary tap jitter.
        if(!moved)return
        preview(x,SidebarLayout.velocity(samples,x,now))
        stopMotion.restart()
    }
    function end(localX,localY){
        if(!tracking)return
        tracking=false
        stopMotion.stop()
        const x=pointerX(localX,localY)
        // Never reinterpret a drag that came back to the seam as a tap.
        if(!moved && !crossedThreshold(x,localY)){
            const tap=tapTarget && Date.now()-pressTime<Qt.styleHints.mousePressAndHoldInterval
            adaptive.finishSidebarResize(tap?tapTarget.minimum:startWidth,0)
            return
        }
        // The release itself isn't evidence of motion after a pause.
        const v=SidebarLayout.velocity(samples,x,Date.now())
        grip.adaptive.finishSidebarResize(requestedWidth(x),v)
    }
    function cancel(){
        if(!tracking)return
        tracking=false
        stopMotion.stop()
        grip.adaptive.cancelResize()
    }
    onPressed:mouse=>begin(mouse.x,mouse.y)
    onPositionChanged:mouse=>{if(pressed)advance(mouse.x,mouse.y)}
    onReleased:mouse=>end(mouse.x,mouse.y)
    onCanceled:cancel()
    MultiPointTouchArea {
        anchors.fill:parent
        containmentMask:grip.containmentMask
        mouseEnabled:false
        maximumTouchPoints:1
        onPressed:points=>{if(points.length)grip.begin(points[0].x,points[0].y)}
        onUpdated:points=>{if(points.length)grip.advance(points[0].x,points[0].y)}
        onReleased:points=>{if(points.length)grip.end(points[0].x,points[0].y)}
        onCanceled:grip.cancel()
        onGestureStarted:gesture=>gesture.grab()
    }
    DragHandler {
        id:penDrag
        enabled:grip.canvasEdge
        target:null
        acceptedDevices:PointerDevice.Stylus|PointerDevice.Airbrush
        acceptedPointerTypes:PointerDevice.Pen|PointerDevice.Eraser
        yAxis.enabled:false
        property point lastPosition
        property bool ownsResize:false
        onActiveChanged:{
            if(active){
                if(grip.tracking)return
                const start=centroid.pressPosition
                lastPosition=centroid.position
                grip.begin(start.x,start.y)
                ownsResize=grip.tracking
                if(ownsResize)grip.advance(lastPosition.x,lastPosition.y)
            }else if(ownsResize){
                ownsResize=false
                grip.end(lastPosition.x,lastPosition.y)
            }
        }
        onCentroidChanged:if(active&&ownsResize){
            lastPosition=centroid.position
            grip.advance(lastPosition.x,lastPosition.y)
        }
    }
    Rectangle {
        objectName:grip.objectName+"Marker"
        anchors.verticalCenter:parent.verticalCenter
        x:Math.round((grip.width-width)*grip.markerAnchor)
        width:grip.tracking||grip.containsMouse||grip.activeFocus?5:3
        height:36;radius:width/2;color:grip.tint
        opacity:grip.canvasEdge&&grip.adaptive.sidebarResizing?0:
            parent.tracking||parent.containsMouse||parent.activeFocus?1:0.72
    }
    CanvasToolIcon {
        objectName:grip.canvasEdge?"sidebarStepArrow":""
        theme:grip.adaptive
        visible:!!grip.tapTarget&&!grip.adaptive.sidebarResizing
        width:18;height:18
        anchors.centerIn:parent
        anchors.horizontalCenterOffset:grip.markerAnchor===1?-2:2
        svg:(grip.tapTarget?.minimum>grip.adaptive.sidebarExtent)!==(grip.adaptive.dockX>0.5)
            ? grip.adaptive.glyphs.chevronRight : grip.adaptive.glyphs.chevronLeft
        ink:grip.tint
        Accessible.ignored:true
    }
}
