import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ThemePalette.js" as Colors
import "SettingsSpacing.js" as SettingGap

// Creating, naming and editing swatch palettes.
CanvasDockPanel {
    id:paletteManager
    required property var colors
    required property var quickSetting
    objectName:"paletteManager"
    property var sourceParameter:null
    property bool returnToColors:false
    readonly property var parameter:sourceParameter||paletteManager.services.activeColorParameter
    function begin(colorPopup,fromSidebar){
        sourceParameter=colorPopup?paletteManager.quickSetting.parameter:null
        returnToColors=!!fromSidebar
        open()
    }
    readonly property var selected:paletteManager.services.namedPalettes.find(p=>p.name===paletteManager.services.activePaletteName)||null
    property int selectedSwatch:-1
    function editSwatch(value) {
        if(!selected || selectedSwatch<0 || selectedSwatch>=selected.colors.length)return
        let colors=selected.colors.slice()
        colors[selectedSwatch]=value
        paletteManager.services.replacePalette(selected.name,colors)
    }
    function moveSwatch(delta) {
        if(!selected || selectedSwatch<0 || selectedSwatch+delta<0 || selectedSwatch+delta>=selected.colors.length)return
        let colors=selected.colors.slice()
        let moved=colors.splice(selectedSwatch,1)[0]
        colors.splice(selectedSwatch+delta,0,moved)
        selectedSwatch+=delta
        paletteManager.services.replacePalette(selected.name,colors)
    }
    desiredWidth:380
    onPanelOpened:{paletteName.text="";selectedSwatch=-1}
    contentItem:ColumnLayout {
        RowLayout {
            Layout.fillWidth:true
            CanvasRailButton {
                services:paletteManager.services
                visible:paletteManager.returnToColors
                glyph:paletteManager.services.glyphSet.arrowRight;rotation:180;label:"Back to Colors"
                onClicked:paletteManager.colors.open()
            }
            Label{text:"Manage swatches";font.pixelSize:22;font.weight:Font.Medium;Layout.fillWidth:true;elide:Text.ElideRight}
            CanvasRailButton{services:paletteManager.services;glyph:paletteManager.services.glyphSet.close;label:"Close swatches";onClicked:paletteManager.close()}
        }
        CanvasScrollView {
            Layout.fillWidth:true;Layout.fillHeight:true
        id:paletteManagerScroll
        implicitHeight:Math.min(paletteBody.implicitHeight,Math.max(100,paletteManager.services.safeHeight-110))
        rightPadding:8
        contentWidth:availableWidth
        clip:true

        ColumnLayout {
            id:paletteBody
            objectName:"paletteManagerBody"
            width:paletteManagerScroll.availableWidth
            spacing:SettingGap.related
            CanvasPaletteSelector {
                services:paletteManager.services
                objectName:"paletteEditorSelection"
                Accessible.name:qsTr("Palette to edit")
                onPalettePicked:paletteManager.selectedSwatch=-1
            }
            CanvasSettingField {
                services:paletteManager.services
                id:paletteName
                objectName:"paletteNameField"
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.setting
                placeholderText:"New palette name"
                Accessible.name:"Palette name"
            }
            RowLayout {
                Layout.fillWidth:true
                Button {
                    objectName:"createPaletteButton"
                    Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                    leftPadding:6;rightPadding:6
                    text:"Create"
                    enabled:paletteManager.services.paletteNameAvailable(paletteName.text)
                    onClicked:if(paletteManager.services.createPalette(paletteName.text,[])){paletteName.clear();paletteManager.selectedSwatch=-1}
                }
                Button {
                    objectName:"duplicatePaletteButton"
                    Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                    leftPadding:6;rightPadding:6
                    text:"Duplicate"
                    enabled:paletteManager.services.paletteNameAvailable(paletteName.text)
                    onClicked:if(paletteManager.services.createPalette(paletteName.text,paletteManager.services.paletteEntries(paletteManager.parameter,paletteManager.services.activePaletteName).map(c=>c[1]))){paletteName.clear();paletteManager.selectedSwatch=-1}
                }
                Button {
                    objectName:"renamePaletteButton"
                    Layout.fillWidth:true;Layout.minimumWidth:0;Layout.preferredWidth:1
                    leftPadding:6;rightPadding:6
                    text:"Rename"
                    enabled:!!paletteManager.selected && paletteManager.services.paletteNameAvailable(paletteName.text)
                    onClicked:{
                        let name=paletteName.text.trim(),old=paletteManager.selected.name
                        paletteManager.services.renamePalette(old,name)
                        paletteName.clear()
                    }
                }
            }
            Label {
                Layout.fillWidth:true
                wrapMode:Text.WordWrap
                visible:!paletteManager.selected
                text:paletteManager.services.activePaletteName===Colors.defaultSwatches
                    ? qsTr("System swatches follow your device. Duplicate them to edit a custom set.")
                    : paletteManager.services.activePaletteName
                        ? qsTr("This built-in palette is read-only. Duplicate it to make it your own.")
                        : qsTr("Tool presets are contributed by the tool. Duplicate them to edit a custom palette.")
            }
            Label {
                visible:!!paletteManager.selected
                Layout.fillWidth:true
                font.bold:true
                Layout.topMargin:SettingGap.section
                text:"Swatches ("+(paletteManager.selected?paletteManager.selected.colors.length:0)+")"
            }
            Label {
                visible:!!paletteManager.selected && paletteManager.selected.colors.length===0
                Layout.fillWidth:true;wrapMode:Text.WordWrap
                color:paletteManager.services.uiOnSurfaceVariant;text:"No swatches yet. Enter a color below to add one."
            }
            Flow {
                Layout.fillWidth:true
                spacing:4
                Repeater {
                    model:paletteManager.selected?paletteManager.selected.colors:[]
                    delegate:ToolButton {
                        required property var modelData
                        required property int index
                        width:paletteManager.services.touchTarget;height:paletteManager.services.touchTarget
                        Accessible.name:paletteManager.services.hex(modelData)
                        checked:paletteManager.selectedSwatch===index
                        background:Rectangle {
                            radius:8;color:paletteManager.services.rgb(modelData)
                            border.width:paletteManager.selectedSwatch===index?3:1
                            border.color:paletteManager.services.uiOnSurfaceVariant
                        }
                        onClicked:{paletteManager.selectedSwatch=index;swatchHex.text=paletteManager.services.hex(modelData)}
                    }
                }
            }
            RowLayout {
                visible:!!paletteManager.selected
                Layout.fillWidth:true
                CanvasSettingField {
                    services:paletteManager.services
                    id:swatchHex
                    Layout.fillWidth:true;Layout.minimumWidth:0
                    placeholderText:"#RRGGBB"
                    Accessible.name:"Swatch color hex"
                    text:paletteManager.services.hex(paletteManager.quickSetting.current)
                    readonly property bool validHex:/^#[0-9a-fA-F]{6}$/.test(text)
                    function rgbValue(){return [parseInt(text.slice(1,3),16),parseInt(text.slice(3,5),16),parseInt(text.slice(5,7),16)]}
                }
                Button {
                    text:"Add"
                    objectName:"paletteAddSwatch"
                    Layout.minimumWidth:0;Layout.preferredWidth:62
                    leftPadding:6;rightPadding:6
                    enabled:swatchHex.validHex
                    onClicked:paletteManager.services.replacePalette(paletteManager.selected.name,paletteManager.selected.colors.concat([swatchHex.rgbValue()]))
                }
                Button {
                    text:"Edit"
                    objectName:"paletteEditSwatch"
                    Layout.minimumWidth:0;Layout.preferredWidth:62
                    leftPadding:6;rightPadding:6
                    enabled:swatchHex.validHex && paletteManager.selectedSwatch>=0
                    onClicked:paletteManager.editSwatch(swatchHex.rgbValue())
                }
            }
            RowLayout {
                visible:!!paletteManager.selected
                Layout.fillWidth:true
                Button {
                    Layout.minimumWidth:48;Layout.preferredWidth:48
                    leftPadding:4;rightPadding:4
                    contentItem:CanvasToolIcon{theme:paletteManager.services;svg:paletteManager.services.glyphSet.arrowRight;rotation:180}
                    Accessible.name:"Move swatch earlier"
                    enabled:paletteManager.selectedSwatch>0
                    onClicked:paletteManager.moveSwatch(-1)
                }
                Button {
                    Layout.minimumWidth:48;Layout.preferredWidth:48
                    leftPadding:4;rightPadding:4
                    contentItem:CanvasToolIcon{theme:paletteManager.services;svg:paletteManager.services.glyphSet.arrowRight}
                    Accessible.name:"Move swatch later"
                    enabled:!!paletteManager.selected && paletteManager.selectedSwatch>=0 && paletteManager.selectedSwatch<paletteManager.selected.colors.length-1
                    onClicked:paletteManager.moveSwatch(1)
                }
                Button {
                    objectName:"paletteRemoveSwatch"
                    Layout.fillWidth:true;Layout.minimumWidth:0;leftPadding:6;rightPadding:6
                    text:"Remove swatch"
                    enabled:paletteManager.selectedSwatch>=0
                    onClicked:{
                        let colors=paletteManager.selected.colors.slice()
                        colors.splice(paletteManager.selectedSwatch,1);paletteManager.selectedSwatch=-1
                        paletteManager.services.replacePalette(paletteManager.selected.name,colors)
                    }
                }
            }
            ThemePaletteEditor {
                visible:!!paletteManager.selected
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.section
                Layout.bottomMargin:SettingGap.section
                paletteEntry:paletteManager.selected
                services:paletteManager.services
                onSaveTheme:appearance=>{
                    if(paletteManager.selected)paletteManager.services.setPaletteTheme(paletteManager.selected.name,appearance)
                }
            }
            Button {
                visible:!!paletteManager.selected
                Layout.fillWidth:true
                text:"Delete palette"
                onClicked:deletePaletteConfirm.open()
            }
        }
    }
    }
    Dialog {
        id:deletePaletteConfirm
        anchors.centerIn:parent
        modal:true
        title:"Delete palette?"
        standardButtons:Dialog.Cancel|Dialog.Ok
        onAccepted:{
            paletteManager.services.savePalettes(paletteManager.services.namedPalettes.filter(p=>p.name!==paletteManager.services.activePaletteName),Colors.defaultSwatches)
            paletteManager.selectedSwatch=-1
        }
    }
}
