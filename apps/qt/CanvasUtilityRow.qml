import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A row that opens something or does something.
ItemDelegate {
    id:utility
    required property var services
    property bool disclosure:false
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
    }
}
