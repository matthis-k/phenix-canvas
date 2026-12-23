import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SidebarEntries.js" as SidebarEntries
import "ToolLabels.js" as ToolLabels

// The order of the sidebar: single tools, and groups with the tools in them.
CanvasDockPanel {
    id:sidebarEditor
    required property var editor
    objectName:"sidebarEditorPanel"
    desiredWidth:380
    function descriptor(id) { return sidebarEditor.editor.tools.find(t=>t.id===id)||null }
    contentItem:ColumnLayout {
        spacing:8
        RowLayout {
            Layout.fillWidth:true
            Label{text:qsTr("Arrange sidebar");font.pixelSize:20;font.weight:Font.Medium;Layout.fillWidth:true;elide:Text.ElideRight}
            CanvasRailButton{services:sidebarEditor.services;glyph:sidebarEditor.services.glyphSet.close;label:qsTr("Close");onClicked:sidebarEditor.close()}
        }
        Label {
            Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:12
            color:sidebarEditor.services.uiOnSurfaceVariant
            text:qsTr("Drag tools into or out of a group. Tap a group to name it and add tools.")
        }
        CanvasReorderList {
            id:entryList
            objectName:"sidebarEntryList"
            Layout.fillWidth:true;Layout.fillHeight:true
            clip:true
            model:SidebarEntries.rows(sidebarEditor.services.sidebarEntries,sidebarEditor.services.sidebarTools)
            onReordered:(id,target)=>{
                const from=model.findIndex(row=>row.id===id),at=contentY
                sidebarEditor.services.arrangeSidebar(SidebarEntries.moved(sidebarEditor.services.sidebarEntries,from,target,
                    sidebarEditor.services.sidebarTools))
                contentY=at
            }
            delegate:ItemDelegate {
                id:entryRow
                required property var modelData
                required property int index
                readonly property var tool:modelData.tool?sidebarEditor.descriptor(modelData.tool):null
                readonly property var group:modelData.header?SidebarEntries.find(sidebarEditor.services.sidebarEntries,modelData.header):null
                readonly property string caption:tool?ToolLabels.name(tool):modelData.tool||(group?SidebarEntries.name(group,sidebarEditor.editor.tools):"")
                readonly property bool lifted:entryList.reordering&&entryList.dragSource===index
                objectName:"sidebarEntry-"+modelData.id
                width:ListView.view.width
                height:sidebarEditor.services.touchTarget
                z:lifted?10:0
                // Only a group opens something.
                hoverEnabled:!!modelData.header||!!modelData.end
                readonly property real indent:20*modelData.depth
                leftPadding:indent
                rightPadding:0;topPadding:0;bottomPadding:0
                onClicked:if(modelData.header||modelData.end)sidebarEditor.services.openLibrary(modelData.header||modelData.end)
                transform:Translate{y:entryList.previewShift(entryRow.index,entryRow.y)}
                background:Rectangle {
                    x:Math.max(0,entryRow.indent-4)
                    width:parent.width-x;radius:8
                    color:entryRow.lifted?sidebarEditor.services.uiSelected:
                        entryRow.modelData.header||entryRow.down?sidebarEditor.services.uiContainer:"transparent"
                    border.width:entryRow.lifted||entryRow.visualFocus?2:0;border.color:sidebarEditor.services.uiFocus
                }
                contentItem:RowLayout {
                    spacing:6
                    CanvasReorderGrip {
                        services:sidebarEditor.services
                        list:entryList;row:entryRow
                        objectName:"sidebarEntryGrip-"+entryRow.modelData.id
                        visible:!entryRow.modelData.end
                        label:qsTr("Move %1").arg(entryRow.caption)
                    }
                    CanvasToolIcon {
                        theme:sidebarEditor.services
                        visible:!!entryRow.tool||!!entryRow.modelData.end
                        Layout.leftMargin:entryRow.modelData.end?12:0
                        svg:entryRow.tool?entryRow.tool.icon||"":sidebarEditor.services.glyphSet.addSmall
                        colorSample:entryRow.tool?.icon_color_sample||""
                        sampleColorHex:colorSample?sidebarEditor.services.hex(sidebarEditor.services.toolColor(entryRow.tool.id,sidebarEditor.services.colorRevision)):""
                        ink:entryRow.tool?sidebarEditor.services.uiOnSurface:sidebarEditor.services.uiPrimary
                    }
                    Label {
                        Layout.fillWidth:true;elide:Text.ElideRight
                        font.weight:entryRow.modelData.header?Font.DemiBold:Font.Normal
                        color:entryRow.modelData.end?sidebarEditor.services.uiPrimary:
                            entryRow.tool||entryRow.group?sidebarEditor.services.uiOnSurface:sidebarEditor.services.uiOnSurfaceVariant
                        text:entryRow.modelData.end?qsTr("Add tools"):
                            entryRow.tool||entryRow.group?entryRow.caption:qsTr("%1 (not in this version)").arg(entryRow.caption)
                    }
                    CanvasRailButton {
                        services:sidebarEditor.services
                        objectName:"sidebarEntryRemove-"+entryRow.modelData.id
                        visible:!entryRow.modelData.end
                        glyph:sidebarEditor.services.glyphSet.close
                        label:qsTr("Remove %1 from the sidebar").arg(entryRow.caption)
                        onClicked:{
                            if(entryRow.modelData.header)sidebarEditor.services.toggleGroupPin(entryRow.modelData.header)
                            else sidebarEditor.services.togglePin(entryRow.modelData.tool,entryRow.modelData.group)
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true
            Button {
                objectName:"newSidebarGroup"
                text:qsTr("New group");Layout.fillWidth:true;implicitHeight:sidebarEditor.services.touchTarget
                onClicked:sidebarEditor.services.openLibrary(sidebarEditor.services.addSidebarGroup())
            }
            Button {
                objectName:"addSidebarTool"
                text:qsTr("Add tool");Layout.fillWidth:true;implicitHeight:sidebarEditor.services.touchTarget
                onClicked:sidebarEditor.services.openLibrary("")
            }
        }
    }
}
