import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A lock and the value it holds, in one frame. Tapping the value resets it.
Rectangle {
    id:stat
    required property var services
    required property var editor
    property string key
    property bool locked
    property string value
    property bool changed
    property string lockLabel
    property string lockHelp
    property string resetLabel
    signal toggleLock()
    signal reset()
    visible:stat.editor.enabled
    radius:9;color:locked?stat.services.uiSelected:"transparent"
    border.width:1;border.color:locked?stat.services.uiFocus:stat.services.uiOutline
    implicitWidth:statRow.implicitWidth;implicitHeight:statRow.implicitHeight
    Layout.minimumWidth:implicitWidth
    Layout.alignment:Qt.AlignVCenter
    Row {
        id:statRow
        CanvasRailButton {
            services:stat.services
            objectName:"viewport"+stat.key+"Lock"
            width:stat.services.touchTarget;height:stat.services.touchTarget
            checkable:true;checked:stat.locked
            // The frame around both parts shows the state.
            background:null
            label:stat.lockLabel
            Accessible.description:stat.lockHelp
            glyph:stat.locked
                ?"M 7 11 V 8 A 5 5 0 0 1 17 8 V 11 M 5 11 H 19 V 21 H 5 Z M 12 15 V 17"
                :"M 7 11 V 8 A 5 5 0 0 1 16 5 M 5 11 H 19 V 21 H 5 Z M 12 15 V 17"
            onClicked:{stat.toggleLock();stat.editor.forceActiveFocus()}
        }
        ToolButton {
            id:statValue
            objectName:"viewport"+stat.key+"Readout"
            text:stat.value
            opacity:stat.changed?1:.6
            background:null
            Accessible.name:stat.resetLabel
            ToolTip.visible:hovered&&stat.changed
            ToolTip.text:stat.resetLabel
            font.pixelSize:13
            leftPadding:0;rightPadding:12
            height:stat.services.touchTarget
            function invoke(){if(stat.changed){stat.reset();stat.editor.forceActiveFocus()}}
            onClicked:invoke()
            TapHandler {
                acceptedDevices:PointerDevice.TouchScreen
                onTapped:statValue.invoke()
            }
        }
    }
}
