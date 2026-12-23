import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// All notebooks on this device.
CanvasDockPanel {
    id:notebookExplorerPanel
    required property var editor
    required property var newDialog
    required property var fileDialog
    required property var notebookMenu
    required property var library
    objectName:"notebookExplorer"
    onClosed:explorerContent.reset()
    function showExplorer() {
        if(opened){close();return}
        notebookExplorerPanel.library.close()
        open()
    }
    contentItem:ColumnLayout {
        RowLayout {
            Layout.fillWidth:true
            CanvasRailButton {
                services:notebookExplorerPanel.services
                glyph:notebookExplorerPanel.services.glyphSet.arrowRight
                rotation:180
                label:qsTr("Back to pages")
                onClicked:notebookExplorerPanel.notebookMenu.openSection("notebook")
            }
            Label {
                text:qsTr("Notebooks")
                Layout.fillWidth:true
                font.pixelSize:23
                font.weight:Font.Medium
            }
            CanvasRailButton{services:notebookExplorerPanel.services;glyph:notebookExplorerPanel.services.glyphSet.close;label:qsTr("Close panel");onClicked:notebookExplorerPanel.close()}
        }
        NotebookExplorer {
            id:explorerContent
            Layout.fillWidth:true
            Layout.fillHeight:true
            currentName:notebookExplorerPanel.editor.notebookName
            notebooks:visible&&notebookExplorerPanel.opened ? notebookExplorerPanel.editor.availableNotebooks : []
            touchTarget:notebookExplorerPanel.services.touchTarget
            canOpen:!notebookExplorerPanel.editor.diagnosticRecording&&!notebookExplorerPanel.editor.pageExportBusy&&!notebookExplorerPanel.editor.fileImportBusy
            onOpenBook:book=>{
                if(notebookExplorerPanel.editor.openRecentNotebook(book.path))notebookExplorerPanel.close()
                else problem=notebookExplorerPanel.editor.error
            }
            onReturnToPages:notebookExplorerPanel.notebookMenu.openSection("notebook")
            onCreateBook:notebookExplorerPanel.newDialog.open()
            onBrowseFiles:{notebookExplorerPanel.close();notebookExplorerPanel.fileDialog.open()}
            onShowFolder:book=>{
                if(!Qt.openUrlExternally(book.folder))problem=qsTr("Could not open this folder.")
            }
            onForgetBook:book=>notebookExplorerPanel.editor.forgetRecentNotebook(book.path)
        }
    }
}
