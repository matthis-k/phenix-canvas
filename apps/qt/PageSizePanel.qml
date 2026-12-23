import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Size and orientation of a page.
CanvasDockPanel {
    id:pageSize
    required property var editor
    required property var notebookMenu
    required property var pages
    objectName:"notebookPageSizeDialog"
    title:!adding?qsTr("Change page size"):
        pageSize.pages.index===pageSize.pages.pages.length-1?qsTr("Add page"):qsTr("Insert after current page")
    property bool adding:true
    property bool returnToNotebook:false
    desiredWidth:390
    function begin(add) {
        returnToNotebook=pageSize.pages.opened
        if(returnToNotebook)pageSize.notebookMenu.close()
        adding=add
        const current=(pageSize.editor.notebookPages.pages||[]).find(p=>p.id===pageSize.editor.notebookPages.active)
        sheetSize.currentIndex=add?5:current&&current.width_mm>0?12:0
        sheetOrientation.currentIndex=0
        pageWidth.text=String(!add&&current&&current.width_mm>0?current.width_mm:210)
        pageHeight.text=String(!add&&current&&current.height_mm>0?current.height_mm:297)
        open()
    }
    function finish(){close()}
    onClosed:{
        const reopen=returnToNotebook
        returnToNotebook=false
        if(reopen)Qt.callLater(()=>{
            if(!pageSize.services.sidebarUtility)pageSize.notebookMenu.openSection("notebook")
        })
    }
    contentItem:CanvasScrollView {
        id:pageSizeScroll
        contentWidth:availableWidth
        ColumnLayout {
            width:pageSizeScroll.availableWidth
            spacing:SettingGap.related
            Label{text:pageSize.title;font.pixelSize:22;Layout.fillWidth:true}
            Label{text:pageSize.adding?"Choose an infinite canvas or a sheet.":"Ink is kept beyond a smaller sheet’s edge.";Layout.fillWidth:true;wrapMode:Text.WordWrap}
            ComboBox {
                id:sheetSize
                objectName:"notebookSheetSize"
                Accessible.name:"Page size"
                Layout.fillWidth:true
                model:["Infinite","DIN A0","DIN A1","DIN A2","DIN A3","DIN A4","DIN A5","DIN A6","DIN A7","DIN A8","DIN A9","DIN A10","Custom size"]
            }
            ComboBox {
                id:sheetOrientation
                objectName:"notebookSheetOrientation"
                Accessible.name:"Page orientation"
                Layout.fillWidth:true
                visible:sheetSize.currentIndex>0&&sheetSize.currentIndex<12
                model:["Portrait","Landscape"]
            }
            GridLayout {
                Layout.fillWidth:true
                columns:2
                visible:sheetSize.currentIndex===12
                Label{text:"Width (mm)"}
                CanvasSettingField{
                    services:pageSize.services
                    id:pageWidth;objectName:"notebookSheetWidth";Accessible.name:"Width in millimetres"
                    widthSample:"10000.00"
                    inputMethodHints:Qt.ImhFormattedNumbersOnly
                    validator:DoubleValidator{bottom:1;top:10000;decimals:2;notation:DoubleValidator.StandardNotation}
                }
                Label{text:"Height (mm)"}
                CanvasSettingField{
                    services:pageSize.services
                    id:pageHeight;objectName:"notebookSheetHeight";Accessible.name:"Height in millimetres"
                    widthSample:"10000.00"
                    inputMethodHints:Qt.ImhFormattedNumbersOnly
                    validator:DoubleValidator{bottom:1;top:10000;decimals:2;notation:DoubleValidator.StandardNotation}
                }
            }
            RowLayout {
                Layout.fillWidth:true
                Layout.topMargin:SettingGap.section
                Button{text:"Cancel";onClicked:pageSize.finish()}
                Item{Layout.fillWidth:true}
                Button{
                    id:applySheet
                    objectName:"applyNotebookSheetSize"
                    text:pageSize.adding?"Add page":"Apply"
                    enabled:sheetSize.currentIndex!==12||(pageWidth.acceptableInput&&pageHeight.acceptableInput)
                    implicitHeight:pageSize.services.touchTarget
                    background:Rectangle{radius:16;color:applySheet.enabled?pageSize.services.uiPrimary:pageSize.services.uiContainer}
                    contentItem:Label{text:applySheet.text;color:applySheet.enabled?"white":pageSize.services.uiOnSurface;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
                    onClicked:{
                        const index=sheetSize.currentIndex
                        const options=index===0?{size:"infinite"}:index===12?{size:"custom",
                            width_mm:Number.fromLocaleString(Qt.locale(),pageWidth.text),
                            height_mm:Number.fromLocaleString(Qt.locale(),pageHeight.text)}:
                            {size:"iso",number:index-1,landscape:sheetOrientation.currentIndex===1}
                        if(!((pageSize.adding?pageSize.editor.insertNotebookPage(options):pageSize.editor.setNotebookPageSize(options))))return
                        pageSize.finish()
                        pageSize.editor.forceActiveFocus()
                    }
                }
            }
        }
    }
}
