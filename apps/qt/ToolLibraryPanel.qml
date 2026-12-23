import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ToolLabels.js" as ToolLabels
import "SidebarEntries.js" as SidebarEntries

// Every tool, to try and to put in the sidebar or in the group open next to it.
CanvasDockPanel {
    id:toolLibrary
    required property var editor
    required property var arrangePanel
    objectName: "toolLibraryPopup"
    readonly property string target:toolLibrary.services.arrangedArea?.group||""
    property string query:""
    // Chosen tags; a tool has to have all of them.
    property var tags:[]
    readonly property var matching:toolLibrary.editor.tools.filter(t=>tags.every(tag=>t.tags.includes(tag))&&
        (!query.trim()||ToolLabels.matches(t,query)))
    readonly property var results:query.trim()?matching:SidebarEntries.onePerFamily(matching)
    // Offer only what narrows the result further.
    readonly property var choices:SidebarEntries.tagsOf(toolLibrary.editor.tools).filter(tag=>tags.includes(tag)||
        matching.some(t=>t.tags.includes(tag))&&!matching.every(t=>t.tags.includes(tag)))
    function reset() { query="";toolSearch.text="";tags=[] }
    desiredWidth:420
    contentItem:ColumnLayout {
        RowLayout {
            Layout.fillWidth:true
            Label{text:"Tools";font.pixelSize:20;font.weight:Font.Medium;Layout.fillWidth:true}
            CanvasRailButton{services:toolLibrary.services;glyph:toolLibrary.services.glyphSet.close;label:"Close tools";onClicked:toolLibrary.close()}
        }
        RowLayout {
            Layout.fillWidth:true
            TextField {
                objectName:"sidebarGroupName"
                visible:toolLibrary.target!==""
                Layout.fillWidth:true
                placeholderText:qsTr("Group name")
                maximumLength:24
                text:toolLibrary.services.arrangedArea?.label||""
                onEditingFinished:toolLibrary.services.renameSidebarGroup(toolLibrary.target,text)
            }
            Button {
                objectName:"newToolGroup"
                visible:toolLibrary.target===""
                Layout.fillWidth:true
                text:qsTr("New group");implicitHeight:toolLibrary.services.touchTarget
                onClicked:toolLibrary.services.arrangeGroup(toolLibrary.services.addSidebarGroup())
            }
            Button {
                objectName:"arrangeSidebar"
                text:qsTr("List");implicitHeight:toolLibrary.services.touchTarget
                Accessible.name:qsTr("Arrange the sidebar as a list")
                onClicked:{toolLibrary.close();toolLibrary.arrangePanel.open()}
            }
        }
        Label {
            Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:12
            color:toolLibrary.services.uiOnSurfaceVariant
            text:toolLibrary.target?qsTr("+ puts a tool in this group. Drag tools to move them, also between the group and the sidebar.")
                :qsTr("+ puts a tool in the sidebar. Drag tools there to move them, drop one on another to make a group, hold a group to open it.")
        }
        RowLayout {
            Layout.fillWidth:true
            TextField {
                id:toolSearch
                objectName:"toolSearchField"
                placeholderText:qsTr("Find a tool or tag")
                Layout.fillWidth:true
                text:toolLibrary.query
                onTextEdited:toolLibrary.query=text
            }
            CanvasRailButton {
                services:toolLibrary.services
                objectName:"clearToolSearch"
                visible:toolLibrary.query.length>0
                glyph:toolLibrary.services.glyphSet.close
                label:"Clear search"
                onClicked:{toolLibrary.query="";toolSearch.text=""}
            }
        }
        CanvasScrollView {
            id:tagScroll
            objectName:"toolTagScroll"
            visible:toolLibrary.choices.length>0
            Layout.fillWidth:true
            Layout.preferredHeight:Math.min(144,tagFlow.implicitHeight)
            clip:true
            contentWidth:availableWidth
            Flow {
                id:tagFlow
                width:tagScroll.availableWidth-8
                spacing:4
                Repeater {
                    model:toolLibrary.choices
                    delegate:Button {
                        id:tagButton
                        required property string modelData
                        objectName:"tool-tag-"+modelData
                        text:SidebarEntries.caption(modelData)
                        highlighted:toolLibrary.tags.includes(modelData)
                        implicitHeight:toolLibrary.services.touchTarget
                        implicitWidth:Math.min(tagFlow.width,Math.max(52,tagLabel.implicitWidth+22))
                        Accessible.checkable:true
                        Accessible.checked:highlighted
                        contentItem:Label {
                            id:tagLabel
                            text:tagButton.text
                            color:toolLibrary.services.uiOnSurface
                            horizontalAlignment:Text.AlignHCenter
                            verticalAlignment:Text.AlignVCenter
                            wrapMode:Text.WordWrap
                        }
                        background:Rectangle {
                            radius:10
                            color:tagButton.highlighted?toolLibrary.services.uiSelected:toolLibrary.services.uiContainer
                            border.width:tagButton.activeFocus?2:0
                            border.color:toolLibrary.services.uiFocus
                            Rectangle {
                                anchors.fill:parent;radius:parent.radius
                                color:toolLibrary.services.uiOnSurface
                                opacity:tagButton.down?0.12:tagButton.hovered?0.08:0
                            }
                        }
                        onClicked:toolLibrary.tags=highlighted?toolLibrary.tags.filter(tag=>tag!==modelData):toolLibrary.tags.concat(modelData)
                    }
                }
            }
        }
        Button {
            objectName:"pinTagGroup"
            readonly property string tag:toolLibrary.tags.length===1&&!toolLibrary.query.trim()?toolLibrary.tags[0]:""
            readonly property bool pinned:SidebarEntries.area(toolLibrary.services.sidebarEntries,toolLibrary.target,toolLibrary.editor.tools)
                .some(entry=>SidebarEntries.tagOf(entry)===tag)
            // The open group may be the one with this tag.
            visible:!!tag&&toolLibrary.services.arrangedArea?.tag!==tag
            Layout.fillWidth:true;implicitHeight:toolLibrary.services.touchTarget
            text:(pinned?qsTr("Remove the group of all “%1” tools"):qsTr("Add all “%1” tools as a group")).arg(SidebarEntries.caption(tag))
            onClicked:toolLibrary.services.toggleTagGroup(tag,toolLibrary.target)
        }
        Label {
            visible:toolLibrary.query.trim().length>0
            text:toolLibrary.results.length+" matching tools"
            color:toolLibrary.services.uiOnSurfaceVariant
            font.pixelSize:12
        }
        Label {
            objectName:"emptyToolSearch"
            visible:toolLibrary.results.length===0
            Layout.fillWidth:true
            Layout.fillHeight:true
            horizontalAlignment:Text.AlignHCenter
            verticalAlignment:Text.AlignVCenter
            wrapMode:Text.WordWrap
            color:toolLibrary.services.uiOnSurfaceVariant
            text:"No matching tools. Try another name or tag."
        }
        CanvasFlickable {
            id:libraryScroll
            objectName:"toolLibraryFlickable"
            visible:toolLibrary.results.length>0
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            readonly property real availableWidth:Math.max(1,width)
            contentWidth:availableWidth
            contentHeight:libraryGrid.implicitHeight
            flickableDirection:Flickable.VerticalFlick
            boundsBehavior:Flickable.StopAtBounds

            GridLayout {
                id:libraryGrid
                width:libraryScroll.availableWidth
                columns:Math.max(width<150?1:2,Math.floor(width/118))
                columnSpacing:6;rowSpacing:6
                Repeater {
                    model:toolLibrary.results
                    delegate:Rectangle {
                        id:toolTile
                        required property var modelData
                        Layout.fillWidth:true;Layout.preferredWidth:100;Layout.preferredHeight:128
                        radius:12
                        readonly property bool searching:!!toolLibrary.query.trim()
                        readonly property var target:searching?modelData:toolLibrary.services.preferredVariant(modelData)
                        property bool selected:toolLibrary.editor.tool===target.id
                        readonly property string caption:searching?ToolLabels.name(modelData):ToolLabels.family(modelData)
                        readonly property string otherTags:modelData.tags.filter(tag=>!toolLibrary.tags.includes(tag)&&tag!==caption.toLowerCase()).join(", ")
                        color:selected?toolLibrary.services.uiSelected:toolLibrary.services.uiContainer
                        border.color:selected?toolLibrary.services.uiFocus:toolLibrary.services.uiOutline
                        ToolButton {
                            id:tileAction
                            objectName:"library-tool-"+toolTile.modelData.id
                            anchors.left:parent.left;anchors.right:parent.right
                            anchors.bottom:parent.bottom;anchors.top:tilePin.bottom
                            padding:4
                            Accessible.name:ToolLabels.qualified(toolTile.modelData,toolTile.caption)
                            Accessible.checkable:true
                            Accessible.checked:toolTile.selected
                            contentItem:Item {
                                Column {
                                    width:parent.width
                                    anchors.verticalCenter:parent.verticalCenter
                                    spacing:4
                                    CanvasToolIcon {
                                        theme:toolLibrary.services
                                        anchors.horizontalCenter:parent.horizontalCenter
                                        svg:toolTile.modelData.icon||(toolTile.modelData.icon_color_sample?"":toolLibrary.services.glyphSet.allTools)
                                        colorSample:toolTile.modelData.icon_color_sample||""
                                        sampleColorHex:colorSample?toolLibrary.services.hex(toolLibrary.services.toolColor(toolTile.modelData.id,toolLibrary.services.colorRevision)):""
                                        ink:colorSample?toolLibrary.services.uiOnSurface:(toolTile.selected?toolLibrary.services.uiPrimary:toolLibrary.services.uiOnSurface)
                                    }
                                    Label {
                                        objectName:"library-caption-"+toolTile.modelData.id
                                        width:parent.width
                                        horizontalAlignment:Text.AlignHCenter
                                        wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight
                                        text:toolTile.caption;font.pixelSize:13
                                        font.weight:toolTile.selected?Font.Medium:Font.Normal;color:toolLibrary.services.uiOnSurface
                                    }
                                    Label {
                                        objectName:"library-tags-"+toolTile.modelData.id
                                        visible:!!toolTile.otherTags
                                        width:parent.width
                                        horizontalAlignment:Text.AlignHCenter
                                        elide:Text.ElideRight;text:toolTile.otherTags
                                        font.pixelSize:10;color:toolLibrary.services.uiOnSurfaceVariant
                                        Accessible.ignored:true
                                    }
                                }
                            }
                            background:Rectangle {
                                radius:10;color:toolLibrary.services.uiOnSurface
                                opacity:tileAction.down?0.12:tileAction.activeFocus?0.10:tileAction.hovered?0.08:0
                            }
                            onClicked:{toolLibrary.close();toolLibrary.services.openTool(toolTile.target)}
                        }
                        Label {
                            objectName:"library-readiness-"+toolTile.modelData.id
                            anchors.left:parent.left;anchors.leftMargin:6;anchors.top:parent.top;anchors.topMargin:8
                            text:toolTile.modelData.readiness==="approved"?"Viable":"WIP"
                            color:toolLibrary.services.uiOnSurfaceVariant;font.pixelSize:11
                            Accessible.name:toolTile.modelData.readiness==="approved"?"User approved":"Work in progress"
                        }
                        CanvasRailButton {
                            services:toolLibrary.services
                            anchors.top:parent.top;anchors.right:parent.right
                            width:toolLibrary.services.touchTarget;height:toolLibrary.services.touchTarget
                            id:tilePin
                            objectName:"library-pin-"+toolTile.modelData.id
                            property bool pinned:toolLibrary.services.pinned(toolTile.modelData.id,toolLibrary.target)
                            label:pinned?qsTr("Unpin %1").arg(ToolLabels.qualified(toolTile.modelData,toolTile.caption))
                                        :qsTr("Pin %1").arg(ToolLabels.qualified(toolTile.modelData,toolTile.caption))
                            checked:pinned
                            glyph:pinned?toolLibrary.services.glyphSet.pushPin:toolLibrary.services.glyphSet.addSmall
                            onClicked:toolLibrary.services.togglePin(toolTile.modelData.id,toolLibrary.target)
                        }
                    }
                }
            }
        }
    }
}
