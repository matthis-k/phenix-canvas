import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The item being carried. It floats beside the sidebar, clear of the finger, and
// says what letting go would do.
Rectangle {
    id:card
    required property var services
    required property DockDrag drag
    readonly property var item:drag.item
    readonly property var target:drag.target
    readonly property string where:drag.drop?.where||""
    // A group that follows a tag keeps what is taken elsewhere.
    readonly property bool copies:!!drag.from?.area.tag&&drag.over!==drag.from
    objectName:"dockDragCard"
    visible:!!item
    width:Math.max(168,row.implicitWidth+24);height:56
    radius:14
    color:card.services.uiSurface
    border.width:where?2:1
    border.color:where?card.services.uiPrimary:card.services.uiOutline
    RowLayout {
        id:row
        anchors.verticalCenter:parent.verticalCenter
        x:12
        spacing:10
        Item {
            implicitWidth:34;implicitHeight:34
            CanvasToolIcon {
                readonly property var tool:card.item?card.services.rememberedMember(card.item):null
                anchors.centerIn:parent
                theme:card.services
                width:28;height:28
                svg:tool?.icon||""
                colorSample:tool?.icon_color_sample||""
                sampleColorHex:colorSample?card.services.hex(card.services.toolColor(tool.id,card.services.colorRevision)):""
                ink:card.services.uiOnSurface
            }
        }
        ColumnLayout {
            spacing:1
            Label{text:card.item?.dock.label||"";color:card.services.uiOnSurface;font.pixelSize:14;font.weight:Font.DemiBold}
            Label {
                objectName:"dockDragAction"
                font.pixelSize:12
                color:card.where?card.services.uiPrimary:card.services.uiOnSurfaceVariant
                text:card.where==="into"?(card.target?.dock.group?qsTr("Add to %1"):qsTr("Group with %1")).arg(card.target?.dock.label||""):
                    card.where==="out"?qsTr("Take out of %1").arg(card.drag.over.area.label):
                    card.where?(card.copies?qsTr("Add here"):qsTr("Move here")):qsTr("Drop between tools or on one")
            }
        }
    }
}
