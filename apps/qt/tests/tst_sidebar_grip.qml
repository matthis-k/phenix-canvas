import QtQuick
import QtTest
import ".." as Shell
import "../SidebarLayout.js" as SidebarLayout

Item {
    id: view
    width: 640
    height: 480

    QtObject {
        id: api
        property int dockX: 0
        property int sidebarCapacity: 480
        property bool sidebarResizing: false
        property bool sidebarUtility: false
        property real sidebarExtent: 0
        readonly property var sidebarLayouts: SidebarLayout.compose([
            [{mode:"family",minimum:68}],
            [{mode:"quick",minimum:52},{mode:"full",minimum:320}]
        ])
        readonly property Item contentItem: view
        readonly property color uiSurface: "white"
        readonly property color uiFocus: "blue"
        readonly property var glyphs: ({chevronLeft:"M 16 6 L 10 12 L 16 18",chevronRight:"M 8 6 L 14 12 L 8 18"})
        function dockInward(x) { return dockX ? -x : x }
        function beginResize() { sidebarResizing=true }
        function previewResize(width,velocity) {}
        function cancelResize() { sidebarResizing=false }
        function resizeSidebar(width) { sidebarExtent=width }
        function finishSidebarResize(width,velocity) {
            sidebarExtent=SidebarLayout.settled(sidebarLayouts,width,velocity,sidebarCapacity)
            sidebarResizing=false
        }
    }

    Shell.CanvasSidebarGrip {
        id: grip
        adaptive: api
        x: 200
        width: 20
        height: view.height
        canvasEdge: true
    }

    TestCase {
        name: "SidebarGrip"
        when: windowShown
        function init() {
            api.sidebarResizing=false
            api.sidebarExtent=0
            api.sidebarCapacity=480
            api.sidebarUtility=false
            api.dockX=0
            grip.canvasEdge=true
        }
        function test_tapStepsAndReturnsToQuick() {
            for(const side of [0,1]){
                api.dockX=side
                api.sidebarExtent=0
                for(const width of [68,120,388,120]){
                    mouseClick(grip,10,240)
                    compare(api.sidebarExtent,width)
                    verify(!api.sidebarResizing)
                }
            }
        }
        function test_touchAndKeyboardRespectCapacity() {
            api.sidebarCapacity=140
            api.sidebarExtent=68
            touchEvent(grip).press(0,grip,10,240).commit()
            touchEvent(grip).release(0,grip,10,240).commit()
            tryCompare(api,"sidebarExtent",120)
            grip.forceActiveFocus()
            keyClick(Qt.Key_Space)
            compare(api.sidebarExtent,68)
            api.dockX=1
            keyClick(Qt.Key_Left)
            compare(api.sidebarExtent,120)
            keyClick(Qt.Key_Left)
            compare(api.sidebarExtent,120)
            api.sidebarExtent=0
            api.sidebarCapacity=40
            compare(grip.tapTarget,null)
        }
        function test_dragBackAndCancelAreNotTaps() {
            mousePress(grip,10,240)
            mouseMove(grip,110,240)
            mouseMove(grip,10,240)
            mouseRelease(grip,10,240)
            compare(api.sidebarExtent,0)
            mousePress(grip,10,240)
            keyClick(Qt.Key_Escape)
            mouseRelease(grip,10,240)
            compare(api.sidebarExtent,0)
            verify(!api.sidebarResizing)
        }
        function test_skipUtilityAndInnerSeams() {
            api.sidebarExtent=68
            api.sidebarUtility=true
            mouseClick(grip,10,240)
            compare(api.sidebarExtent,68)
            api.sidebarUtility=false
            grip.canvasEdge=false
            mouseClick(grip,10,240)
            compare(api.sidebarExtent,68)
        }
    }
}
