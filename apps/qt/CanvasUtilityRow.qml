import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A row that opens something or does something.
ItemDelegate {
    id:utility
    required property var services
    property bool disclosure:false
    // A setting that is on or off. The owner changes `ticked`.
    property bool boxed:false
    property bool ticked:false
    Accessible.checkable:boxed
    Accessible.checked:ticked
    implicitHeight:utility.services.touchTarget
    font.pixelSize:15
    Layout.fillWidth:true
    background:Rectangle{
        radius:10
        color:utility.highlighted?utility.services.uiSelected:utility.down||utility.hovered?utility.services.uiContainer:"transparent"
        border.width:utility.activeFocus?2:0
        border.color:utility.services.uiFocus
    }
    contentItem:RowLayout{
        Label {
            Layout.fillWidth:true
            text:utility.text
            font:utility.font
            color:utility.enabled?utility.services.uiOnSurface:utility.services.uiOnSurfaceVariant
            elide:Text.ElideRight
        }
        CanvasToolIcon{
            theme:utility.services
            visible:utility.disclosure
            svg:utility.services.glyphSet.chevronRight
            ink:utility.services.uiOnSurfaceVariant
            width:18;height:18
        }
        Rectangle {
            visible:utility.boxed
            implicitWidth:20;implicitHeight:20;radius:4
            color:utility.ticked?utility.services.uiPrimary:"transparent"
            border.width:2;border.color:utility.ticked?utility.services.uiPrimary:utility.services.uiOnSurfaceVariant
            CanvasToolIcon {
                theme:utility.services;visible:utility.ticked
                anchors.centerIn:parent;width:18;height:18
                svg:utility.services.glyphSet.check;ink:utility.services.uiSurface
            }
        }
    }
}
