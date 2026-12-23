import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Paper color, pattern and spacing.
CanvasDockPanel {
    id:paperSettings
    required property var editor
    objectName:"paperSettings"
    title:"Canvas paper"
    property bool documentColor:false
    property string slot:""
    function begin(){
        paperPattern.currentIndex=paperSettings.services.paperStyle.pattern
        customPaper.checked=paperSettings.services.paperStyle.customColor
        const authored=paperSettings.editor.documentPaint.catalog?.paper
        slot=authored&&authored.slot?authored.slot:""
        documentColor=!!authored
        paperColor.text=authored?paperSettings.services.hex(authored.fallback):paperSettings.services.paperStyle.color
        paperX.value=paperSettings.services.paperStyle.x
        paperY.value=paperSettings.services.paperStyle.y
        open()
    }
    desiredWidth:380
    onClosed:paperSettings.editor.forceActiveFocus()
    contentItem:CanvasScrollView {
        id:paperSettingsScroll
        contentWidth:availableWidth
        ColumnLayout {
            width:paperSettingsScroll.availableWidth
            spacing:SettingGap.related
            Label{text:paperSettings.title;font.pixelSize:22;Layout.fillWidth:true}
            Label{ text:"Paper is only visible on the canvas. Spacing is in canvas units."; wrapMode:Text.WordWrap; Layout.fillWidth:true; Layout.bottomMargin:SettingGap.setting }
            CanvasUtilitySection {services:paperSettings.services;text:qsTr("PATTERN");Layout.leftMargin:0}
            ComboBox {
                id:paperPattern
                objectName:"paperPattern"
                Accessible.name:"Paper pattern"
                Layout.fillWidth:true
                model:["Plain","Ruled","Rectangular grid","Hexagonal grid","Dot grid"]
            }
            GridLayout {
                columns:2
                visible:paperPattern.currentIndex>0
                Label {
                    visible:paperX.visible
                    text:paperPattern.currentIndex===3?"Hex side length":"Horizontal spacing"
                }
                SpinBox {
                    id:paperX
                    objectName:"paperX"
                    Accessible.name:paperPattern.currentIndex===3?"Hex side length":"Horizontal spacing"
                    visible:paperPattern.currentIndex>1
                    editable:true;from:8;to:512
                }
                Label{visible:paperY.visible;text:paperPattern.currentIndex===1?"Line spacing":"Vertical spacing"}
                SpinBox {
                    id:paperY
                    objectName:"paperY"
                    Accessible.name:paperPattern.currentIndex===1?"Line spacing":"Vertical spacing"
                    visible:paperPattern.currentIndex!==3
                    editable:true;from:8;to:512
                }
            }
            CanvasUtilitySection {services:paperSettings.services;text:qsTr("PAPER COLOR");Layout.leftMargin:0}
            ComboBox{
                objectName:"paperPaintSource"
                Accessible.name:"Paper color source"
                Layout.fillWidth:true
                model:["Device paper color","Fixed document RGB"].concat(paperSettings.services.documentSlotKeys.map(key=>paperSettings.services.documentSlot(key).label+" ("+key+")"),
                    paperSettings.slot&&!paperSettings.services.documentSlot(paperSettings.slot)?["Unavailable ("+paperSettings.slot+")"]:[])
                currentIndex:!paperSettings.documentColor?0:!paperSettings.slot?1:
                    paperSettings.services.documentSlot(paperSettings.slot)?2+paperSettings.services.documentSlotKeys.indexOf(paperSettings.slot):model.length-1
                onActivated:index=>{
                    paperSettings.documentColor=index>0
                    paperSettings.slot=index<2?"":(paperSettings.services.documentSlotKeys[index-2]||paperSettings.slot)
                    const chosen=paperSettings.services.documentSlot(paperSettings.slot)
                    if(chosen)paperColor.text=paperSettings.services.hex(chosen.rgb)
                }
            }
            Label{
                visible:paperSettings.documentColor&&!!paperSettings.slot&&!paperSettings.services.documentSlot(paperSettings.slot)
                Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:"This palette lacks the selected Paper key. Using the saved fallback instead."
            }
            CheckBox{id:customPaper;objectName:"customPaper";visible:!paperSettings.documentColor;text:"Custom device color"}
            CanvasSettingField {
                services:paperSettings.services
                id:paperColor
                objectName:"paperColor"
                visible:paperSettings.documentColor||customPaper.checked
                Accessible.name:paperSettings.slot?"Paper fallback RGB hex":"Paper RGB hex"
                placeholderText:"#faf9f4"
                widthSample:"#WWWWWW"
                validator:RegularExpressionValidator{regularExpression:/#[0-9a-fA-F]{6}/}
            }
            RowLayout {
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.section
                Item{Layout.fillWidth:true}
                Button{text:"Cancel";onClicked:paperSettings.close()}
                Button {
                    id:commitPaperStyle
                    objectName:"applyPaperSettings"
                    text:"Apply"
                    enabled:(!paperSettings.documentColor&&!customPaper.checked)||paperColor.acceptableInput
                    implicitHeight:paperSettings.services.touchTarget
                    background:Rectangle{radius:16;color:commitPaperStyle.enabled?paperSettings.services.uiPrimary:paperSettings.services.uiContainer}
                    contentItem:Label{text:commitPaperStyle.text;color:commitPaperStyle.enabled?"white":paperSettings.services.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:{
                        const draft=paperSettings.services.paintDraft()
                        const paper=paperSettings.documentColor?{slot:paperSettings.slot||null,fallback:paperSettings.services.parsePaintHex(paperColor.text)}:null
                        if(JSON.stringify(draft.paper)!==JSON.stringify(paper)){
                            draft.paper=paper
                            if(!paperSettings.editor.setDocumentPaint(draft))return
                        }
                        if(!paperSettings.services.applyPaperStyle({pattern:paperPattern.currentIndex,
                            customColor:paperSettings.documentColor?paperSettings.services.paperStyle.customColor:customPaper.checked,
                            color:paperSettings.documentColor?paperSettings.services.paperStyle.color:paperColor.text,
                            x:paperX.value,y:paperY.value},true))return
                        paperSettings.close()
                    }
                }
            }
        }
    }
}
