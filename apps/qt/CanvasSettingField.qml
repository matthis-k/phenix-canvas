import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Templates as T

// The compact visible field is not the hit box: the entire control remains
// available to pen, finger and keyboard.
T.TextField {
    id: field
    required property var services
    property string unit: ""
    property string widthSample: ""
    implicitHeight: Math.max(services.touchTarget, textMetric.height + 16)
    Layout.minimumHeight:implicitHeight
    implicitWidth: widthSample.length
        ? Math.max(services.touchTarget, Math.ceil(Math.max(textMetric.advanceWidth,textMetric.width)) + leftPadding + rightPadding + 2)
        : Math.max(services.touchTarget, 100)
    topInset: Math.max(0, (height - Math.max(28,textMetric.height+10))/2)
    bottomInset: topInset
    leftInset:0
    rightInset:0
    leftPadding:8
    rightPadding:unitLabel.visible ? unitLabel.implicitWidth + 12 : 8
    topPadding:0
    bottomPadding:0
    verticalAlignment:TextInput.AlignVCenter
    color:services.uiOnSurface
    selectionColor:services.uiFocus
    selectedTextColor:services.uiContainer
    selectByMouse:true
    Accessible.name:placeholderText

    // A hint, not a floating label: the settings row already supplies the label.
    Text {
        visible:field.length===0 && !field.inputMethodComposing && field.placeholderText.length>0
        text:field.placeholderText
        color:field.services.uiOnSurfaceVariant
        font:field.font
        x:field.leftPadding
        width:Math.max(0,field.width-field.leftPadding-field.rightPadding)
        anchors.verticalCenter:parent.verticalCenter
        elide:Text.ElideRight
        horizontalAlignment:field.horizontalAlignment
        Accessible.ignored:true
    }
    TextMetrics {
        id:textMetric
        font:field.font
        text:field.widthSample || "0"
    }
    background:Rectangle {
        radius:6
        color:field.services.uiContainer
        border.color:field.activeFocus?field.services.uiFocus:field.services.uiOutline
        border.width:field.activeFocus?2:1
    }
    Label {
        id:unitLabel
        visible:field.unit.length>0
        text:field.unit
        color:field.services.uiOnSurfaceVariant
        font:field.font
        anchors.right:parent.right
        anchors.rightMargin:7
        anchors.verticalCenter:parent.verticalCenter
        Accessible.ignored:true
    }
}
