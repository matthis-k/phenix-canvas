import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Drawing boards and diagrams of a page.
CanvasDockPanel {
    id:framesIndexPanel
    required property var editor
    required property var frames
    objectName:"framesIndexPanel"
    desiredWidth:360
    property rect originalArea
    function begin(){
        originalArea=framesIndexPanel.services.visibleViewArea()
        open()
    }
    contentItem:FramesIndex{
        services:framesIndexPanel.editor
        host:framesIndexPanel.frames
        chrome:framesIndexPanel.frames.chrome
        captureArea:framesIndexPanel.originalArea
        closePanel:()=>framesIndexPanel.close()
    }
}
