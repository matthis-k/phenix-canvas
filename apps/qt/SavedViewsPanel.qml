import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Places to come back to.
CanvasDockPanel {
    id:savedViewsPanel
    required property var editor
    required property var frames
    objectName:"savedViewsPanel"
    property rect captureArea
    property var renaming:null
    desiredWidth:360
    onPanelOpened:{captureArea=savedViewsPanel.services.visibleViewArea();savedViewName.clear();externalTarget.clear()}
    onClosed:renaming=null
    function providerLabel(entry) {
        if(entry.provider==="canvas.external")return qsTr("Web link")
        if(entry.provider==="canvas.viewport")return qsTr("Canvas view")
        if(entry.provider==="canvas.page")return qsTr("Notebook page")
        return savedViewsPanel.frames.destinationLabel(entry)||qsTr("Unavailable type")
    }
    contentItem:ColumnLayout {
        spacing:SettingGap.related
        RowLayout {
            Layout.fillWidth:true
            Label{text:qsTr("Saved views");font.pixelSize:23;Layout.fillWidth:true}
            CanvasRailButton{services:savedViewsPanel.services;glyph:savedViewsPanel.services.glyphSet.close;label:qsTr("Close saved views");onClicked:savedViewsPanel.close()}
        }
        Label {
            visible:savedViewsPanel.editor.savedDestinations.length===0
            text:qsTr("Save a canvas view to return to the same area later.")
            Layout.fillWidth:true;wrapMode:Text.Wrap;color:savedViewsPanel.services.uiOnSurfaceVariant
        }
        CanvasListView {
            id:savedDestinationList
            objectName:"savedDestinationList"
            Layout.fillWidth:true;Layout.fillHeight:true
            model:savedViewsPanel.editor.savedDestinations
            clip:true
            delegate:RowLayout {
                id:savedRow
                required property var modelData
                width:ListView.view.width
                spacing:4
                ItemDelegate {
                    objectName:"savedDestination-"+savedRow.modelData.id
                    Layout.fillWidth:true;Layout.minimumWidth:0
                    implicitHeight:66
                    Accessible.name:savedRow.modelData.label
                    Accessible.description:savedViewsPanel.providerLabel(savedRow.modelData)
                    contentItem:RowLayout {
                        spacing:8
                        Image {
                            id:targetPreview
                            property string pageId:savedRow.modelData.payload?.page_id||""
                            Layout.preferredWidth:44;Layout.preferredHeight:48
                            visible:status===Image.Ready
                            fillMode:Image.PreserveAspectFit
                            source:pageId?savedViewsPanel.editor.pagePreview(pageId):""
                            Accessible.ignored:true
                            Connections {
                                target:savedViewsPanel.editor
                                function onPagePreviewReady(id,image){if(id===targetPreview.pageId)targetPreview.source=image}
                            }
                        }
                        CanvasToolIcon {
                            theme:savedViewsPanel.services
                            visible:!targetPreview.visible
                            svg:savedViewsPanel.services.glyphSet.bookmark
                            ink:savedViewsPanel.services.uiIndicator
                            Layout.preferredWidth:44
                        }
                        ColumnLayout {
                            Layout.fillWidth:true
                            Label {
                                text:savedRow.modelData.label;elide:Text.ElideRight
                                Layout.fillWidth:true;font.weight:Font.Medium
                            }
                            Label {
                                text:savedViewsPanel.providerLabel(savedRow.modelData)
                                Layout.fillWidth:true;font.pixelSize:11;color:savedViewsPanel.services.uiOnSurfaceVariant
                            }
                        }
                    }
                    onClicked:{
                        const destination=savedRow.modelData.id
                        savedViewsPanel.close()
                        Qt.callLater(()=>{
                            if(!savedViewsPanel.editor.followSavedDestination(destination,savedViewsPanel.services.visibleViewArea()))
                                savedViewsPanel.open()
                        })
                    }
                }
                CanvasRailButton {
                    services:savedViewsPanel.services
                    objectName:"renameSavedDestination-"+savedRow.modelData.id
                    glyph:savedViewsPanel.services.glyphSet.adjustments
                    label:qsTr("Rename saved view")
                    onClicked:{
                        savedViewsPanel.renaming=savedRow.modelData.id
                        savedViewName.text=savedRow.modelData.label
                        savedViewName.forceActiveFocus()
                    }
                }
                CanvasRailButton {
                    services:savedViewsPanel.services
                    glyph:savedViewsPanel.services.glyphSet.close
                    label:qsTr("Remove saved view")
                    onClicked:savedViewsPanel.editor.removeSavedDestination(savedRow.modelData.id)
                }
            }
        }
        TextField {
            id:savedViewName
            objectName:"savedViewName"
            Layout.fillWidth:true;implicitHeight:savedViewsPanel.services.touchTarget
            maximumLength:80;placeholderText:qsTr("Name this view or link")
            Accessible.name:qsTr("Saved view name")
        }
        TextField {
            id:externalTarget
            objectName:"savedViewUrl"
            visible:!savedViewsPanel.renaming
            Layout.fillWidth:true;implicitHeight:savedViewsPanel.services.touchTarget
            maximumLength:2048
            inputMethodHints:Qt.ImhUrlCharactersOnly
            placeholderText:qsTr("Optional web address")
            Accessible.name:placeholderText
        }
        Button {
            objectName:"saveCurrentView"
            Layout.fillWidth:true;implicitHeight:savedViewsPanel.services.touchTarget
            highlighted:true;enabled:!!savedViewName.text.trim()
            text:savedViewsPanel.renaming?qsTr("Save name"):externalTarget.text.trim()?qsTr("Save link"):qsTr("Save current view")
            onClicked:{
                const label=savedViewName.text
                const ok=savedViewsPanel.renaming?savedViewsPanel.editor.renameSavedDestination(savedViewsPanel.renaming,label):
                    externalTarget.text.trim()?savedViewsPanel.editor.saveExternalDestination(label,externalTarget.text.trim()):
                    savedViewsPanel.editor.saveViewportDestination(label,savedViewsPanel.services.visibleViewArea())
                if(ok){savedViewsPanel.renaming=null;savedViewName.clear();externalTarget.clear()}
            }
        }
    }
}
