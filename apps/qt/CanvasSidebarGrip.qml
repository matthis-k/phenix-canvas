import QtQuick
import QtQuick.Controls
import "SidebarLayout.js" as SidebarLayout

// Navigation taps do not own resize gestures. The dedicated grip owns
// its pointer from press through lift (including outside its hit target).
MouseArea {
    required property var adaptive
    id:grip
    property string action:"Resize sidebar"
    property real startWidth:0
    property real startX:0
    property double pressTime:0
    property bool moved:false
    property real lastX:0
    property real markerOffset:0
    readonly property real cueExtent:adaptive.sidebarResizing && !adaptive.sidebarUtility ? adaptive.sidebarSnapWidth : adaptive.sidebarExtent
    readonly property bool canGrow: !!adjacent(1,cueExtent)
    readonly property bool canShrink: !!adjacent(-1,cueExtent)
    // Keep visual meaning and hit availability separate: a grab is still
    // allowed to finish if an external resize removes its last detent.
    readonly property string cue: canGrow && canShrink ? "both" : canGrow || canShrink
        ? (canGrow !== (adaptive.dockX > 0.5) ? "right" : "left") : "none"
    property color tint:grip.adaptive.uiFocus
    function pointerX(localX,localY) {
        return grip.adaptive.dockInward(mapToItem(grip.adaptive.contentItem,localX,localY).x)
    }
    height:56;width:22
    enabled:tracking||canGrow||canShrink
    hoverEnabled:true
    preventStealing:true
    cursorShape:Qt.SplitHCursor
    activeFocusOnTab:true
    Accessible.role:Accessible.Slider
    Accessible.name:action
    readonly property var tapTarget:!adaptive.sidebarUtility ? adjacent(1) || adjacent(-1) : null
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
    Keys.onLeftPressed:step(grip.adaptive.dockInward(-1))
    Keys.onRightPressed:step(grip.adaptive.dockInward(1))
    Keys.onEscapePressed:event=>{if(tracking)cancel();else event.accepted=false}
    function adjacent(direction,width=adaptive.sidebarExtent){
        return SidebarLayout.adjacent(adaptive.sidebarLayouts,width,direction,0,adaptive.sidebarCapacity)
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
        pressTime=Date.now()
        moved=false
        lastX=startX
        tracking=true
        grip.adaptive.beginResize(0)
    }
    function requestedWidth(x) {
        return Math.max(0,startWidth+x-startX)
    }
    function crossedThreshold(x,y) {
        return Math.abs(x-startX)>=Qt.styleHints.startDragDistance
    }
    function advance(localX,localY){
        if(!tracking)return
        const x=pointerX(localX,localY)
        if(!moved && crossedThreshold(x,localY))moved=true
        if(x===lastX)return
        lastX=x
        // Ignore mouse/touch tap jitter; there is no speed-based promotion.
        if(moved) adaptive.previewResize(requestedWidth(x))
    }
    function end(localX,localY){
        if(!tracking)return
        tracking=false
        const x=pointerX(localX,localY)
        // Never reinterpret a drag that came back to the seam as a tap.
        if(!moved && !crossedThreshold(x,localY)){
            const tap=tapTarget && Date.now()-pressTime<Qt.styleHints.mousePressAndHoldInterval
            adaptive.finishSidebarResize(tap?tapTarget.minimum:startWidth,false)
            return
        }
        grip.adaptive.finishSidebarResize(requestedWidth(x),true)
    }
    function cancel(){
        if(!tracking)return
        tracking=false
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
        visible:grip.cue!=="none"
        anchors.verticalCenter:parent.verticalCenter
        x:(grip.width-width)/2+grip.markerOffset
        width:12;height:36;radius:width/2;color:grip.adaptive.uiFocus
        Canvas {
            id:directionArt
            objectName:"sidebarStepArrow"
            anchors.centerIn:parent;width:8;height:12
            onPaint:{
                const p=getContext("2d");p.reset()
                const pill=parent
                const c=pill.color
                const l=.2126*c.r+.7152*c.g+.0722*c.b
                p.fillStyle=l>.55?"#111827":"#ffffff"
                p.beginPath()
                if(grip.cue==="both"){
                    p.moveTo(0,6);p.lineTo(4,2);p.lineTo(8,6);p.lineTo(4,10)
                }else{
                    const right=grip.cue==="right"
                    const x=v=>right?v:8-v
                    for(const [i,point] of [[1,1],[7,6],[1,11],[1,8],[4,6],[1,4]].entries()){
                        if(i===0)p.moveTo(x(point[0]),point[1]);else p.lineTo(x(point[0]),point[1])
                    }
                }
                p.closePath();p.fill()
            }
            Connections {
                target:grip
                function onCueChanged(){directionArt.requestPaint()}
                function onTintChanged(){directionArt.requestPaint()}
            }

        }
    }
}
