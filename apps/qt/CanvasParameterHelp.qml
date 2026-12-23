import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Help for one setting, shown while hovering or after a tap.
ToolButton {
    required property var services
    id:help
    property string description:""
    visible:description.length>0
    Layout.preferredWidth:26;Layout.preferredHeight:26
    padding:0;text:"?";font.pixelSize:13
    focusPolicy:Qt.NoFocus
    Accessible.name:description
    property bool disclosed:false
    hoverEnabled:true
    onClicked:disclosed=!disclosed
    onHoveredChanged:if(!hovered)disclosed=false
    property var descriptor:({})
    property var values:({})
    property string toolId:""
    objectName:"parameter-help-"+(descriptor.key||"")
    ToolTip {
        id:helpTip
        visible:help.visible&&(help.hovered||help.disclosed)
        delay:help.disclosed?0:350
        timeout:6000
        width:240
        contentItem:ColumnLayout {
            Label {Layout.fillWidth:true;text:help.description;wrapMode:Text.WordWrap;color:help.services.uiOnSurface}
            CanvasStrokePreview {
                services:help.services
                objectName:"help-preview-"+(help.descriptor.key||"")
                helpIllustration:true
                Layout.fillWidth:true;Layout.preferredHeight:44
                visible:help.descriptor.kind && (help.descriptor.kind.type==="number"||help.descriptor.kind.type==="range")
                sample:help.descriptor.kind && help.descriptor.kind.type==="range"
                toolId:help.toolId;descriptor:help.descriptor;values:help.values
                previewEnabled:helpTip.visible
            }
            Label {visible:help.descriptor.kind && (help.descriptor.kind.type==="number"||help.descriptor.kind.type==="range");text:help.descriptor.kind.type==="range"?"Current pressure response":"Minimum → maximum";font.pixelSize:11;color:help.services.uiOnSurfaceVariant}
        }
        background:Rectangle{radius:8;color:help.services.uiSurface;border.color:help.services.uiOutline}
    }
}
