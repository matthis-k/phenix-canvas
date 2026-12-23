import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Copying, sharing and exporting a page or notebook.
CanvasDockPanel {
    id:sharePanel
    required property var editor
    required property var frameOverlay
    required property var copyDialog
    required property var exportDialog
    objectName:"shareNotebookPanel"
    property rect frame:Qt.rect(0,0,0,0)
    readonly property bool framed:frame.width>0&&frame.height>0
    property bool includePaper:true
    readonly property var formats:["png","jpeg","pdf"]
    readonly property var formatLabels:["PNG","JPEG","PDF"]
    readonly property string formatKey:formats[exportFormat.currentIndex]||"png"
    readonly property bool currentOnly:formatKey!=="pdf"||exportScope.currentIndex===0
    property var selectedIds:[]
    property bool pickingPages:false
    onClosed:pickingPages=false
    function begin(){
        frame=Qt.rect(0,0,0,0)
        includePaper=true
        exportFormat.currentIndex=0
        exportScope.currentIndex=0
        selectedIds=[]
        open()
    }
    function openDestination(){
        sharePanel.exportDialog.formatKey=formatKey
        sharePanel.exportDialog.formatLabel=formatLabels[exportFormat.currentIndex]||"PNG"
        sharePanel.exportDialog.pageIds=currentOnly?[]:exportScope.currentIndex===1?selectedIds.slice():
            (sharePanel.editor.notebookPages.pages||[]).filter(page=>!page.hidden).map(page=>page.id)
        sharePanel.exportDialog.region=currentOnly?frame:Qt.rect(0,0,0,0)
        sharePanel.exportDialog.includePaper=includePaper
        close()
        sharePanel.exportDialog.open()
    }
    contentItem:StackLayout {
        currentIndex:sharePanel.pickingPages?1:0
        ColumnLayout {
            RowLayout {
                Layout.fillWidth:true
                Label{text:qsTr("Share / Export");font.pixelSize:23;font.weight:Font.Medium;Layout.fillWidth:true}
                CanvasRailButton{services:sharePanel.services;glyph:sharePanel.services.glyphSet.close;label:qsTr("Close export");onClicked:sharePanel.close()}
            }
            CanvasUtilityRow{
                services:sharePanel.services
                objectName:"saveNotebookCopyButton"
                enabled:!sharePanel.editor.diagnosticRecording&&!sharePanel.editor.pageExportBusy&&!sharePanel.editor.fileImportBusy
                text:qsTr("Save editable copy…")
                Accessible.description:qsTr("Save all pages as an editable Canvas notebook.")
                onClicked:{
                    sharePanel.close()
                    if(Qt.platform.os==="android") sharePanel.editor.chooseNotebookCopy(false)
                    else sharePanel.copyDialog.open()
                }
            }
            CanvasUtilitySection{services:sharePanel.services;text:qsTr("FORMAT")}
            ComboBox {
                id:exportFormat
                objectName:"exportFormat"
                Accessible.name:qsTr("Export format")
                Layout.fillWidth:true
                implicitHeight:sharePanel.services.touchTarget
                model:[qsTr("PNG image"),qsTr("JPEG image"),qsTr("PDF document")]
            }
            CanvasUtilitySection{services:sharePanel.services;text:qsTr("INCLUDE")}
            ComboBox {
                id:exportScope
                objectName:"exportPageScope"
                Accessible.name:qsTr("Pages included in PDF")
                visible:sharePanel.formatKey==="pdf"
                Layout.fillWidth:true
                implicitHeight:sharePanel.services.touchTarget
                model:[qsTr("Current page"),qsTr("Selected pages"),qsTr("Whole notebook")]
            }
            CanvasUtilityRow {
                services:sharePanel.services
                objectName:"chooseExportPages"
                visible:sharePanel.formatKey==="pdf"&&exportScope.currentIndex===1
                text:sharePanel.selectedIds.length
                    ?qsTr("Choose pages (%1 selected)…").arg(sharePanel.selectedIds.length)
                    :qsTr("Choose pages…")
                disclosure:true
                onClicked:exportPagePicker.begin()
            }
            CanvasUtilityRow {
                services:sharePanel.services
                visible:sharePanel.currentOnly
                text:qsTr("Whole page")
                highlighted:!sharePanel.framed
                Accessible.checkable:true;Accessible.checked:highlighted
                onClicked:sharePanel.frame=Qt.rect(0,0,0,0)
            }
            CanvasUtilityRow {
                services:sharePanel.services
                objectName:"chooseExportRegion"
                visible:sharePanel.currentOnly
                text:sharePanel.framed?qsTr("Redraw selected region…"):qsTr("Choose a region…")
                highlighted:sharePanel.framed;disclosure:true
                Accessible.checkable:true;Accessible.checked:highlighted
                enabled:Math.abs(sharePanel.editor.viewRotation)<.00001
                onClicked:{sharePanel.close();sharePanel.services.framingExport=true;sharePanel.frameOverlay.forceActiveFocus()}
            }
            Label{
                Layout.fillWidth:true;wrapMode:Text.WordWrap;color:sharePanel.services.uiOnSurfaceVariant
                text:{
                    if(sharePanel.currentOnly&&Math.abs(sharePanel.editor.viewRotation)>=.00001)
                        return qsTr("Reset canvas rotation to draw a region. Whole-page output is already upright.")
                    if(sharePanel.formatKey==="pdf"){
                        if(sharePanel.currentOnly&&sharePanel.framed)
                            return qsTr("Only the framed region will be included, fitted to A4.")
                        return qsTr("Sized pages keep their dimensions. All artwork on each infinite page fits on A4.")
                    }
                    if(sharePanel.framed)return qsTr("Only the framed region will be included.")
                    return qsTr("Sized paper keeps its page bounds. Infinite pages use the bounds of your artwork.")
                }
            }
            CheckBox {
                text:qsTr("Include paper and pattern")
                checked:sharePanel.includePaper;implicitHeight:sharePanel.services.touchTarget
                onToggled:sharePanel.includePaper=checked
            }
            Label{
                visible:!sharePanel.includePaper&&sharePanel.formatKey!=="png"
                Layout.fillWidth:true;wrapMode:Text.WordWrap;color:sharePanel.services.uiOnSurfaceVariant
                text:qsTr("Areas without ink will be white.")
            }
            Item{Layout.fillHeight:true}
            Button {
                objectName:"savePageExportButton"
                Layout.alignment:Qt.AlignRight
                implicitHeight:sharePanel.services.touchTarget
                text:qsTr("Save %1…").arg(sharePanel.formatLabels[exportFormat.currentIndex]||"PNG")
                highlighted:true
                enabled:!sharePanel.editor.pageExportBusy&&!sharePanel.editor.diagnosticRecording&&
                    (sharePanel.currentOnly||exportScope.currentIndex===2||sharePanel.selectedIds.length>0)
                onClicked:sharePanel.openDestination()
            }
        }
        ColumnLayout {
            id:exportPagePicker
            objectName:"exportPagePicker"
            property var draft:[]
            function begin(){
                draft=sharePanel.selectedIds.slice()
                sharePanel.pickingPages=true
            }
            function accept(){
                sharePanel.selectedIds=draft
                sharePanel.pickingPages=false
            }
            RowLayout {
                Layout.fillWidth:true
                CanvasRailButton{
                    services:sharePanel.services
                    glyph:sharePanel.services.glyphSet.arrowRight;rotation:180;label:qsTr("Back to export")
                    onClicked:sharePanel.pickingPages=false
                }
                Label{
                    Layout.fillWidth:true
                    text:qsTr("Choose pages for PDF")
                    font.pixelSize:20;font.weight:Font.Medium
                }
            }
            CanvasListView {
                Layout.fillWidth:true
                Layout.fillHeight:true
                clip:true
                model:sharePanel.editor.notebookPages.pages||[]
                delegate:CheckDelegate {
                    required property var modelData
                    required property int index
                    objectName:"exportPageChoice-"+modelData.id
                    width:ListView.view.width
                    implicitHeight:sharePanel.services.touchTarget
                    text:modelData.title
                        ?qsTr("Page %1 · %2").arg(index+1).arg(modelData.title)
                        :qsTr("Page %1").arg(index+1)
                    checked:exportPagePicker.draft.includes(modelData.id)
                    onToggled:exportPagePicker.draft=checked?exportPagePicker.draft.concat([modelData.id]):
                        exportPagePicker.draft.filter(id=>id!==modelData.id)
                }
            }
            Button {
                text:qsTr("Use selected pages")
                Layout.alignment:Qt.AlignRight
                implicitHeight:sharePanel.services.touchTarget
                highlighted:true
                enabled:exportPagePicker.draft.length>0
                onClicked:exportPagePicker.accept()
            }
        }
    }
}
