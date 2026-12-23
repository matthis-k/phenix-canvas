import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// One of several methods or variants offered by a plugin. The label determines
// the height; a narrow panel never trades a name for dots.
ToolButton {
    required property var services
    id:optionCard
    required property var presentation
    property string glyphObjectName:""
    Layout.fillWidth:true
    Layout.fillHeight:true
    Layout.minimumWidth:optionCard.services.touchTarget
    Layout.preferredWidth:1
    Layout.minimumHeight:72
    Layout.preferredHeight:Math.max(72, contentItem.implicitHeight+topPadding+bottomPadding)
    padding:6
    topInset:0
    bottomInset:0
    Accessible.name:text
    Accessible.checkable:true
    Accessible.checked:checked
    ToolTip.visible:hovered
    ToolTip.text:text
    background:Rectangle {
        radius:8
        color:optionCard.checked?optionCard.services.uiSelected:optionCard.down||optionCard.hovered?optionCard.services.uiContainer:"transparent"
        border.color:optionCard.checked||optionCard.visualFocus?optionCard.services.uiPrimary:optionCard.services.uiOutline
        border.width:optionCard.checked||optionCard.visualFocus?2:1
    }
    contentItem:ColumnLayout {
        spacing:SettingGap.related
        CanvasChoiceIcon {
            theme:optionCard.services
            objectName:optionCard.glyphObjectName
            Layout.alignment:Qt.AlignHCenter
            Layout.preferredWidth:32
            Layout.preferredHeight:32
            presentation:optionCard.presentation
        }
        Label {
            Layout.fillWidth:true
            Layout.minimumWidth:0
            text:optionCard.text
            horizontalAlignment:Text.AlignHCenter
            wrapMode:Text.Wrap
            font.pixelSize:12
            color:optionCard.services.uiOnSurface
        }
    }
}
