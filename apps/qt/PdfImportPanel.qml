import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Which pages of a PDF to import, and how.
CanvasDockPanel {
    id:pdfImportPanel
    required property var editor
    objectName:"pdfImportOptions"
    title:qsTr("Import PDF")
    property url source
    property string toolId
    function begin(url,id) {
        source=url
        toolId=id
        pdfDestination.currentIndex=0
        pdfLayout.currentIndex=0
        pdfPageScope.currentIndex=0
        pdfPageRange.text=""
        pdfGridColumns.value=3
        open()
    }
    contentItem:ColumnLayout {
        spacing:9
        RowLayout {
            Layout.fillWidth:true
            Label{text:pdfImportPanel.title;font.pixelSize:22;Layout.fillWidth:true}
            CanvasRailButton{services:pdfImportPanel.services;glyph:pdfImportPanel.services.glyphSet.close;label:qsTr("Cancel import");onClicked:pdfImportPanel.close()}
        }
        Label{text:qsTr("Destination");Layout.fillWidth:true}
        ComboBox {
            id:pdfDestination;objectName:"pdfImportDestination"
            Layout.fillWidth:true
            Accessible.name:qsTr("PDF import destination")
            model:[qsTr("New notebook"),qsTr("After current page")]
        }
        Label{text:qsTr("Layout");Layout.fillWidth:true}
        ComboBox {
            id:pdfLayout;objectName:"pdfImportLayout"
            Layout.fillWidth:true
            Accessible.name:qsTr("PDF layout")
            model:[qsTr("One notebook page per PDF page"),qsTr("Grid on an infinite canvas")]
        }
        Label{
            Layout.fillWidth:true;wrapMode:Text.WordWrap;color:pdfImportPanel.services.uiOnSurfaceVariant
            text:pdfLayout.currentIndex===0
                ?qsTr("Keeps each PDF page at its original size.")
                :qsTr("Places the chosen pages together as locked backgrounds on one infinite page.")
        }
        RowLayout {
            visible:pdfLayout.currentIndex===1;Layout.fillWidth:true
            Label{text:qsTr("Columns");Layout.fillWidth:true}
            SpinBox{id:pdfGridColumns;from:1;to:6;value:3;Accessible.name:qsTr("Grid columns")}
        }
        Label{text:qsTr("Pages");Layout.fillWidth:true}
        ComboBox{
            id:pdfPageScope;objectName:"pdfImportPageScope";Layout.fillWidth:true;Accessible.name:qsTr("Pages to import")
            model:[qsTr("All pages"),qsTr("Page or range")]
        }
        TextField {
            id:pdfPageRange;objectName:"pdfImportPageRange"
            Layout.fillWidth:true
            visible:pdfPageScope.currentIndex===1
            placeholderText:qsTr("For example, 4 or 2–8")
            Accessible.name:qsTr("Page number or range")
            validator:RegularExpressionValidator{regularExpression:/[1-9][0-9]*(\s*[-–]\s*[1-9][0-9]*)?/}
        }
        Item{Layout.fillHeight:true}
        Button {
            objectName:"confirmPdfImportButton"
            Layout.alignment:Qt.AlignRight;implicitHeight:pdfImportPanel.services.touchTarget
            text:qsTr("Import PDF");highlighted:true
            enabled:!pdfImportPanel.editor.fileImportBusy&&(pdfPageScope.currentIndex===0||pdfPageRange.acceptableInput)
            onClicked:if(pdfImportPanel.editor.startPdfImport(pdfImportPanel.source,pdfLayout.currentIndex===1,
                         pdfPageScope.currentIndex===1?pdfPageRange.text:"",pdfGridColumns.value,
                         pdfDestination.currentIndex===1,pdfImportPanel.toolId))
                pdfImportPanel.close()
        }
    }
}
