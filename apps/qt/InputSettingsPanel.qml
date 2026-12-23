import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Pen, finger and key behavior.
CanvasDockPanel {
    id: inputSettings
    required property var editor
    objectName:"inputSettingsPanel"
    property var draft: []
    desiredWidth:480
    minimumPanelWidth:320
    title: "Input bindings"
    onClosed: inputSettings.editor.forceActiveFocus()
    contentItem: ColumnLayout {
        Label{text:inputSettings.title;font.pixelSize:22;Layout.fillWidth:true}
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "Use + to combine signals, e.g. key.space or mod.ctrl+key.z. Device scope is optional. Higher priority wins. Hold bindings select a tool for the next gesture only." }
        CanvasListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: SettingGap.section
            model: inputSettings.draft.length
            delegate: ColumnLayout {
                id: bindingRow
                required property int index
                property var rule: inputSettings.draft[index]
                width: ListView.view.width
                spacing:SettingGap.related
                RowLayout {
                    Layout.fillWidth: true
                    CanvasSettingField {services:inputSettings.services; Layout.fillWidth: true; text: bindingRow.rule.chord.join("+"); placeholderText: "Chord"; onTextEdited: bindingRow.rule.chord=text.split("+").map(s=>s.trim()).filter(s=>s.length) }
                    ComboBox {
                        model: ["hold","select","toggle","action"]
                        currentIndex: model.indexOf(bindingRow.rule.mode)
                        onActivated: bindingRow.rule.mode=currentText
                    }
                    ToolButton { text: "Remove"; onClicked: { let d=inputSettings.draft.slice(); d.splice(bindingRow.index,1); inputSettings.draft=d } }
                }
                RowLayout {
                    Layout.fillWidth: true
                    CanvasSettingField {services:inputSettings.services; Layout.fillWidth: true; text: bindingRow.rule.target; placeholderText: "Target ID"; onTextEdited: bindingRow.rule.target=text }
                    CanvasSettingField {services:inputSettings.services; Layout.preferredWidth: 84; text: (bindingRow.rule.devices || []).join(","); placeholderText: "Devices"; onTextEdited: bindingRow.rule.devices=text.split(",").map(s=>s.trim()).filter(s=>s.length) }
                }
                CanvasSettingField {services:inputSettings.services; Layout.fillWidth: true; text: (bindingRow.rule.tools || []).join(","); placeholderText: "Active tool scopes (optional, comma-separated IDs)"; onTextEdited: bindingRow.rule.tools=text.split(",").map(s=>s.trim()).filter(s=>s.length) }
                RowLayout {
                    Layout.fillWidth:true
                    CheckBox { text: "Exact modifiers"; checked: !!bindingRow.rule.exact_modifiers; onToggled: bindingRow.rule.exact_modifiers=checked }
                    Item {Layout.fillWidth:true}
                    Label {text:qsTr("Priority")}
                    SpinBox { from: -1000; to: 1000; value: bindingRow.rule.priority || 0; Accessible.name:qsTr("Priority");onValueModified: bindingRow.rule.priority=value }
                }
                MenuSeparator { Layout.fillWidth: true; Layout.topMargin:SettingGap.related }
            }
        }
        RowLayout {
            Button {text:"Cancel";onClicked:inputSettings.close()}
            Button { text: "Add"; onClicked: inputSettings.draft=inputSettings.draft.concat([{chord:["key.space"],devices:["mouse","pen"],mode:"hold",target:inputSettings.editor.tool,input:null,priority:0,exact_modifiers:true,allow_during_gesture:false}]) }
            Button { text: "Reset bindings"; onClicked: inputSettings.draft=JSON.parse(JSON.stringify(inputSettings.editor.defaultBindings())) }
            Item { Layout.fillWidth: true }
            Button { text: "Apply"; highlighted: true; onClicked: { if(inputSettings.editor.setBindings(inputSettings.draft)) inputSettings.close() } }
        }
    }
}
