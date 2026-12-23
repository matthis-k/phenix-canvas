import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// One pinned setting in full size.
CanvasDockPanel {
    id: quickPopup
    required property var editor
    required property var swatchManager
    required property var pagePalette
    required property var colorDialog
    objectName: "quickSettingsPopup"
    property var parameter: ({})
    property string toolId:""
    property var menuData:({})
    property bool fromSettings:false
    property var current: menuData.panel && parameter.key ? quickPopup.services.resolvedBrushColor(menuData.panel.values,parameter.key) : null
    property var kind: parameter.kind || ({})
    readonly property bool angleDial: kind.type==="number" && parameter.slider_style==="angle"
    function choose(v) { if(quickPopup.services.applyParameter(toolId,parameter.key,v))close() }
    function formatNumber(v) {
        return Number.isFinite(Number(v)) ? String(Number((Number(v)*(parameter.percentage?100:1)).toPrecision(5))) : ""
    }
    desiredWidth:360
    title: parameter.label || "Quick setting"
    // Unsubmitted numeric text is a draft; slider changes apply live.
    onPanelOpened: if(kind.type==="number")quickValue.text=formatNumber(current)
    // Numeric sliders apply immediately; typed text still requires validation.
    onClosed: {quickPopup.colorDialog.close();fromSettings=false}
    contentItem:CanvasScrollView {
        implicitHeight:Math.min(quickPopupBody.implicitHeight,Math.max(100,quickPopup.services.safeHeight-110))
        contentWidth:availableWidth

        clip:true
        ColumnLayout {
        id:quickPopupBody
        width:quickPopup.availableWidth
        spacing:SettingGap.related
        RowLayout {
            Layout.fillWidth:true
            Label{text:quickPopup.title;font.pixelSize:22;Layout.fillWidth:true;elide:Text.ElideRight}
            CanvasRailButton{services:quickPopup.services;glyph:quickPopup.services.glyphSet.close;label:"Close setting";onClicked:quickPopup.close()}
        }
        CanvasStrokePreview {
            services:quickPopup.services
            objectName:"popup-live-stroke"
            Layout.fillWidth:true;Layout.preferredHeight:renderedPreview?64:0
            Layout.bottomMargin:renderedPreview?SettingGap.setting:0
            sample:true;toolId:quickPopup.toolId
            values:quickPopup.menuData.panel?quickPopup.menuData.panel.values:({})
            previewEnabled:quickPopup.opened
        }
        RowLayout {
            visible:quickPopup.kind.type==="color"
            Layout.fillWidth:true
            Rectangle {
                Layout.preferredWidth:28;Layout.preferredHeight:28
                radius:5
                color:quickPopup.services.rgb(quickPopup.current)
                border.color:quickPopup.services.uiOutline
                Accessible.role:Accessible.Graphic
                Accessible.name:qsTr("Current color: %1").arg(quickPopup.services.hex(quickPopup.current))
            }
            CanvasPaletteSelector {services:quickPopup.services;objectName:"paletteSelector"}
        }
        Flow {
            id:presetFlow
            visible:quickPopup.kind.type==="color"||quickPopup.kind.type==="choice"
            Layout.fillWidth: true
            spacing: 4
            readonly property int choiceColumns:Math.max(1,Math.min(3,(quickPopup.kind.choices||[]).length,Math.floor((width+spacing)/100)))
            Repeater {
                model:quickPopup.kind.type==="color"?quickPopup.services.paletteEntries(quickPopup.parameter):
                    quickPopup.kind.type==="choice"?(quickPopup.kind.choices||[]):[]
                delegate: Button {
                    id:presetButton
                    required property var modelData
                    required property int index
                    objectName:"preset-"+quickPopup.parameter.key+"-"+index
                    property var optionValue:modelData[1]
                    text:quickPopup.kind.type==="color"?"":modelData[0]
                    Accessible.name:quickPopup.kind.type==="color"?modelData[0]:text
                    width:quickPopup.kind.type==="color"?quickPopup.services.touchTarget:Math.max(48,Math.floor((presetFlow.width-(presetFlow.choiceColumns-1)*presetFlow.spacing)/presetFlow.choiceColumns))
                    height:quickPopup.kind.type==="choice"?Math.max(48,presetLabel.implicitHeight+(quickPopup.kind.icons?40:16)):48
                    implicitWidth:width;implicitHeight:height
                    topInset:0;bottomInset:0;leftInset:0;rightInset:0
                    topPadding:0;bottomPadding:0;leftPadding:0;rightPadding:0
                    readonly property bool labelFits:!presetLabel.truncated && presetLabel.paintedWidth<=presetLabel.width+1 && presetLabel.paintedHeight<=height
                    contentItem:Item {
                        Column {
                            visible:quickPopup.kind.type!=="color"
                            width:Math.max(1,presetButton.width-12)
                            anchors.centerIn:parent;spacing:4
                            Rectangle {
                                anchors.horizontalCenter:parent.horizontalCenter
                                visible:quickPopup.kind.type==="number" && (quickPopup.parameter.key==="width" || quickPopup.parameter.key==="opacity")
                                width:32;height:quickPopup.parameter.key==="width"?Math.max(1,Math.min(12,Number(presetButton.optionValue))):6
                                radius:height/2
                                color:quickPopup.services.rgb(quickPopup.menuData.panel ? quickPopup.menuData.panel.values.color : null)
                                opacity:quickPopup.parameter.key==="opacity"?Number(presetButton.optionValue):1
                            }
                            CanvasChoiceIcon {
                                theme:quickPopup.services
                                visible:!!quickPopup.kind.icons
                                anchors.horizontalCenter:parent.horizontalCenter
                                presentation:quickPopup.kind.icons?quickPopup.kind.icons[presetButton.index]:null
                            }
                            Text {
                                id:presetLabel
                                width:parent.width
                                horizontalAlignment:Text.AlignHCenter
                                wrapMode:Text.WordWrap
                                text:presetButton.text;color:quickPopup.services.uiOnSurface;font.pixelSize:12
                            }
                        }
                        CanvasToolIcon {
                            theme:quickPopup.services
                            visible:quickPopup.kind.type==="color" && presetButton.highlighted
                            anchors.centerIn:parent
                            svg:quickPopup.services.glyphSet.check
                            ink:visible&&(Number(presetButton.optionValue[0])+Number(presetButton.optionValue[1])+Number(presetButton.optionValue[2])>480)?"#182433":"white"
                        }
                    }
                    background: Rectangle {radius:quickPopup.kind.type==="color"?6:8;color:quickPopup.kind.type==="color"?quickPopup.services.rgb(presetButton.optionValue):(presetButton.highlighted?quickPopup.services.uiSelected:quickPopup.services.uiContainer);border.width:presetButton.highlighted?3:1;border.color:presetButton.highlighted?quickPopup.services.uiPrimary:quickPopup.services.uiOutline}
                    highlighted: !(quickPopup.kind.type==="color"&&quickPopup.menuData.panel?.values.color_slot) && JSON.stringify(optionValue)===JSON.stringify(quickPopup.current)
                    onClicked: quickPopup.choose(optionValue)
                }
            }
        }
        CanvasUtilityRow {
            services:quickPopup.services
            objectName:"managePalettesButton"
            visible:quickPopup.kind.type==="color"
            text:"Manage swatches…"
            onClicked:quickPopup.swatchManager.begin(true)
        }
        CanvasUtilityRow {
            services:quickPopup.services
            objectName:"manageLinkedPalettesButton"
            visible:quickPopup.kind.type==="color"
            text:"Document palettes…"
            onClicked:{quickPopup.close();quickPopup.pagePalette.begin()}
        }
        Label{
            readonly property string slot:quickPopup.menuData.panel?.values.color_slot||""
            visible:quickPopup.kind.type==="color"&&quickPopup.parameter.key==="color"&&!!slot&&!quickPopup.services.documentSlot(slot)
            Layout.fillWidth:true;wrapMode:Text.WordWrap
            text:"Linked key “"+slot+"” is missing. Using fallback "+quickPopup.services.hex(quickPopup.current)+"."
        }
        Label{
            visible:linkedBrushSwatches.visible
            Layout.topMargin:SettingGap.section
            text:"Linked document swatches";font.pixelSize:12;color:quickPopup.services.uiOnSurfaceVariant
        }
        Flow{
            id:linkedBrushSwatches
            visible:quickPopup.kind.type==="color"&&quickPopup.parameter.key==="color"&&quickPopup.menuData.panel?.values.color_slot!==undefined&&quickPopup.services.documentSlotKeys.length>0
            Layout.fillWidth:true;spacing:4
            Repeater{
                model:quickPopup.services.documentSlotKeys
                delegate:Button{
                    required property string modelData
                    id:linkedSwatch
                    readonly property var swatch:quickPopup.services.documentSlot(modelData)
                    objectName:"namedBrushSwatch-"+modelData
                    text:swatch?swatch.label:""
                    highlighted:modelData===quickPopup.menuData.panel?.values.color_slot
                    Accessible.name:"Linked swatch "+text+" ("+modelData+")"
                    leftPadding:24
                    implicitHeight:quickPopup.services.touchTarget
                    background:Rectangle{
                        radius:10;color:linkedSwatch.highlighted?quickPopup.services.uiSelected:quickPopup.services.uiContainer
                        border.color:linkedSwatch.highlighted?quickPopup.services.uiPrimary:quickPopup.services.uiOutline
                    }
                    contentItem:Label{text:linkedSwatch.text;color:quickPopup.services.uiOnSurface;verticalAlignment:Text.AlignVCenter}
                    Rectangle{
                        x:8;anchors.verticalCenter:parent.verticalCenter
                        width:10;height:10;radius:5
                        color:linkedSwatch.swatch?quickPopup.services.rgb(linkedSwatch.swatch.rgb):quickPopup.services.uiOutline
                        border.color:quickPopup.services.uiOutline
                    }
                    onClicked:if(quickPopup.editor.selectNamedBrushColor(quickPopup.toolId,modelData))quickPopup.close()
                }
            }
        }
        Label {visible:quickPopup.kind.type==="color" && quickPopup.services.recentColors.length>0;Layout.topMargin:SettingGap.section;text:"Recent colors";font.pixelSize:12;color:quickPopup.services.uiOnSurfaceVariant}
        Flow {
            visible:quickPopup.kind.type==="color" && quickPopup.services.recentColors.length>0
            Layout.fillWidth:true;spacing:4
            Repeater {
                model:quickPopup.services.recentColors
                delegate:Button {
                    id:recentSwatch
                    required property var modelData
                    implicitWidth:quickPopup.services.touchTarget;implicitHeight:quickPopup.services.touchTarget;padding:0
                    Accessible.name:quickPopup.services.hex(modelData)
                    background:Rectangle{radius:22;color:quickPopup.services.rgb(recentSwatch.modelData);border.color:quickPopup.services.uiOutline}
                    onClicked:quickPopup.choose(modelData)
                }
            }
        }
        Button {
            id:customColorButton
            objectName:"customColorButton"
            visible:quickPopup.kind.type==="color"
            Layout.fillWidth:true
            text:"Custom color…"
            onClicked:{
                quickPopup.colorDialog.anchorBox=quickPopup.services.anchorRect(quickPopup)
                quickPopup.colorDialog.targetTool=quickPopup.toolId
                quickPopup.colorDialog.targetKey=quickPopup.parameter.key
                if(quickPopup.current && quickPopup.current.length===3){
                    quickPopup.services.loadColor(quickPopup.current)
                    quickPopup.colorDialog.open()
                }
            }
        }
        GuideAngleDial {
            objectName:"quickGuideAngleDial"
            visible:quickPopup.angleDial
            Layout.alignment:Qt.AlignHCenter
            Layout.preferredWidth:Math.min(290,quickPopup.availableWidth)
            Layout.preferredHeight:Math.max(145,Math.min(width,quickPopup.services.safeHeight-215))
            services:quickPopup.services
            descriptor:quickPopup.parameter
            value:Number(quickPopup.current)||0
            onEdited:next=>{
                quickValue.text=quickPopup.formatNumber(next)
                quickPopup.services.queueParameter(quickPopup.toolId,quickPopup.parameter.key,next)
            }
            onFinished:quickPopup.services.flushParameter(quickPopup.toolId,quickPopup.parameter.key)
        }
        GridLayout {
            id:quickValueGrid
            visible:quickPopup.kind.type==="number"
            Layout.fillWidth:true
            readonly property bool alongside:!quickPopup.angleDial&&quickPopup.availableWidth>=270
            columns:alongside?3:2
            columnSpacing:SettingGap.inline
            rowSpacing:SettingGap.related
            CanvasStylusSlider {
                id:quickSlider
                onPenMoved:t=>{
                    const next=toValue(t)
                    quickValue.text=quickPopup.formatNumber(next)
                    quickPopup.services.queueParameter(quickPopup.toolId,quickPopup.parameter.key,next)
                }
                onPenFinished:quickPopup.services.flushParameter(quickPopup.toolId,quickPopup.parameter.key)
                objectName:"quickParameterSlider"
                visible: quickPopup.kind.type==="number"&&!quickPopup.angleDial
                Layout.row:0
                Layout.column:0
                Layout.columnSpan:quickValueGrid.alongside?1:2
                Layout.fillWidth:true
                Layout.minimumWidth:90
                Layout.preferredHeight:quickPopup.services.touchTarget
                leftPadding:8;rightPadding:8
                background:CanvasSemanticTrack {
                    services:quickPopup.services
                    objectName:"popup-preview-"+quickPopup.parameter.key
                    x:quickSlider.leftPadding+5;y:(quickSlider.height-height)/2
                    width:quickSlider.availableWidth-10;height:36
                    descriptor:quickPopup.parameter
                    fraction:quickSlider.displayPosition;mirrored:quickSlider.mirrored;tickGroup:"popup";focused:quickSlider.visualFocus
                }
                handle:Rectangle {
                    x:quickSlider.leftPadding+(quickSlider.mirrored?1-quickSlider.displayPosition:quickSlider.displayPosition)*(quickSlider.availableWidth-width)
                    y:(quickSlider.height-height)/2
                    width:10;height:40;radius:3;color:"transparent"
                }
                from: 0
                to: 1
                Accessible.name:quickPopup.parameter.label || "Value"
                readonly property real displayPosition:pressed?fromValue(toValue(value)):position
                function toValue(t){return quickPopup.services.sliderValue(quickPopup.parameter,t)}
                function fromValue(v){return quickPopup.services.sliderFraction(quickPopup.parameter,v)}
                value: fromValue(Number(quickPopup.current)||0)
                onMoved: {
                    let next=toValue(value)
                    quickValue.text=quickPopup.formatNumber(next)
                    quickPopup.services.queueParameter(quickPopup.toolId,quickPopup.parameter.key,next)
                }
                onPressedChanged:if(!pressed)quickPopup.services.flushParameter(quickPopup.toolId,quickPopup.parameter.key)
            }
            CanvasSettingField {
                services:quickPopup.services
                id: quickValue
                objectName:"quickNumericValue"
                Layout.row:quickValueGrid.alongside||quickPopup.angleDial?0:1
                Layout.column:quickValueGrid.alongside?1:0
                Layout.alignment:quickValueGrid.alongside?Qt.AlignRight:Qt.AlignLeft
                horizontalAlignment:Text.AlignRight
                widthSample:quickPopup.parameter.percentage?"100.00":"−123.45"
                unit:quickPopup.angleDial?"°":quickPopup.parameter.percentage?"%":""
                property real parsedValue:text.trim().length ? Number(text)/(quickPopup.parameter.percentage?100:1) : NaN
                text: quickPopup.formatNumber(quickPopup.current)
                Accessible.name:(quickPopup.parameter.label || "Value")+(quickPopup.parameter.percentage?" (percent)":"")
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                onAccepted: if (quickApply.enabled) quickPopup.choose(quickPopup.parameter.integer ? Math.round(parsedValue) : parsedValue)
            }
            Button {
                id: quickApply
                Layout.row:quickValueGrid.alongside||quickPopup.angleDial?0:1
                Layout.column:quickValueGrid.alongside?2:1
                Layout.alignment:Qt.AlignLeft
                text: "Apply"
                enabled: Number.isFinite(quickValue.parsedValue) && quickValue.parsedValue>=quickPopup.kind.min && quickValue.parsedValue<=quickPopup.kind.max
                onClicked: quickPopup.choose(quickPopup.parameter.integer ? Math.round(quickValue.parsedValue) : quickValue.parsedValue)
            }
        }
        }
    }
}
