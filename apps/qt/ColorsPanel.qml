import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ThemePalette.js" as Colors

// The active color and the palettes to pick it from.
CanvasDockPanel {
    id:colorsPanel
    required property var editor
    required property var swatchManager
    required property var pagePalette
    objectName:"colorsSidebar"
    desiredWidth:248
    minimumPanelWidth:198
    contentItem:ColumnLayout {
        spacing:8
        RowLayout {
            Layout.fillWidth:true
            Label{text:"Colors";font.pixelSize:22;font.weight:Font.Medium;Layout.fillWidth:true}
            CanvasRailButton{services:colorsPanel.services;glyph:colorsPanel.services.glyphSet.close;label:"Close colors";onClicked:colorsPanel.close()}
        }
        Label {
            Layout.fillWidth:true
            text:colorsPanel.services.activeColorParameter?"Active tool: "+(colorsPanel.services.activeToolDescriptor.label||colorsPanel.editor.tool):"The active tool has no color."
            elide:Text.ElideRight;color:colorsPanel.services.uiOnSurfaceVariant
        }
        CanvasScrollView {
            objectName:"colorsPaletteScroll"
            Layout.fillWidth:true;Layout.fillHeight:true
            contentWidth:availableWidth;clip:true

            ColumnLayout {
                width:colorsPanel.availableWidth
                spacing:8
                Repeater {
                    model:colorsPanel.services.paletteChoices
                    delegate:Pane {
                        id:paletteCard
                        required property int index
                        required property var modelData
                        objectName:"sidebar-palette-card-"+index
                        Layout.fillWidth:true
                        padding:6
                        readonly property bool selected:colorsPanel.services.activePaletteName===modelData.key
                        readonly property var entries:colorsPanel.services.paletteEntries(colorsPanel.services.activeColorParameter,modelData.key)
                        function selectCollection() {
                            colorsPanel.services.selectSwatchPalette(modelData.key)
                        }
                        background:Rectangle {
                            radius:10;color:paletteCard.selected?colorsPanel.services.uiSelected:colorsPanel.services.uiContainer
                            border.width:1
                            border.color:paletteCard.selected?colorsPanel.services.uiFocus:colorsPanel.services.uiOutline
                        }
                        contentItem:ColumnLayout {
                            spacing:0
                            CanvasUtilityRow {
                                services:colorsPanel.services
                                objectName:"sidebar-palette-select-"+paletteCard.index
                                text:paletteCard.modelData.key===Colors.defaultSwatches
                                    ? paletteCard.modelData.shortLabel : paletteCard.modelData.label
                                Accessible.name:paletteCard.modelData.label
                                highlighted:paletteCard.selected
                                Accessible.checkable:true;Accessible.checked:paletteCard.selected
                                onClicked:paletteCard.selectCollection()
                            }
                            Flow {
                                id:paletteChips
                                Layout.fillWidth:true
                                spacing:2
                                readonly property int columns:Math.max(1,Math.floor((width+spacing)/36))
                                readonly property int chipSize:Math.min(40,Math.floor((width+spacing)/columns)-spacing)
                                Repeater {
                                    model:paletteCard.entries
                                    delegate:ToolButton {
                                        id:paletteChip
                                        required property int index
                                        required property var modelData
                                        objectName:"sidebar-palette-color-"+paletteCard.index+"-"+index
                                        width:paletteChips.chipSize;height:width;padding:0
                                        enabled:!!colorsPanel.services.activeColorParameter
                                        Accessible.name:qsTr("%1, %2").arg(paletteCard.modelData.label).arg(modelData[0])
                                        readonly property bool selected:paletteCard.selected && colorsPanel.services.activeColor!==null
                                            && colorsPanel.services.hex(modelData[1])===colorsPanel.services.hex(colorsPanel.services.activeColor)
                                        Accessible.checkable:true;Accessible.checked:selected
                                        background:Rectangle {
                                            anchors.centerIn:parent;width:Math.max(1,parent.width-6);height:width;radius:4
                                            color:colorsPanel.services.rgb(paletteChip.modelData[1])
                                            border.color:paletteChip.selected||paletteChip.visualFocus?colorsPanel.services.uiFocus:colorsPanel.services.uiOutline
                                            border.width:paletteChip.selected||paletteChip.visualFocus?2:1
                                        }
                                        onClicked:{
                                            const active=colorsPanel.services.activeColorParameter
                                            if(active && colorsPanel.services.applyParameter(colorsPanel.editor.tool,active.key,modelData[1]))
                                                paletteCard.selectCollection()
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        CanvasUtilityRow {
            services:colorsPanel.services
            text:qsTr("Use palette default")
            objectName:"sidebarUsePaletteForeground"
            visible:!!colorsPanel.services.activeColorParameter&&colorsPanel.editor.canUsePaletteForeground(colorsPanel.editor.tool,colorsPanel.services.activeColorParameter.key)
            onClicked:colorsPanel.editor.usePaletteForeground(colorsPanel.editor.tool,colorsPanel.services.activeColorParameter.key)
        }
        CanvasUtilityRow {
            services:colorsPanel.services
            text:qsTr("Manage swatches…");disclosure:true
            objectName:"sidebarManageSwatches"
            onClicked:colorsPanel.swatchManager.begin(false,true)
        }
        CanvasUtilityRow {
            services:colorsPanel.services
            text:qsTr("Document palettes…");disclosure:true
            objectName:"sidebarDocumentPalettes"
            onClicked:colorsPanel.pagePalette.begin()
        }
    }
}
