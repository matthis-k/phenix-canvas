import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "ToolLabels.js" as ToolLabels
import "SidebarEntries.js" as SidebarEntries

// Every tool, to try and to pin.
CanvasDockPanel {
    id:toolLibrary
    required property var editor
    required property var arrangePanel
    // The sidebar group the pins belong to; empty for the sidebar itself.
    property string target:""
    readonly property var targets:[{id:"",name:qsTr("Sidebar")}].concat(SidebarEntries.groups(toolLibrary.services.sidebarEntries)
        .map(g=>({id:g.group.id,name:SidebarEntries.name(g.group,toolLibrary.editor.tools)})))
    readonly property var catalogGroup:toolLibrary.editor.tools.find(t=>t.gesture&&t.group?.label===toolLibrary.services.toolGroup)?.group||null
    objectName: "toolLibraryPopup"
    property string query:""
    readonly property var results:toolLibrary.services.shownTools(query)
    desiredWidth:420
    onOpenedChanged:if(!opened)toolLibrary.services.arrangeGroup("")
    contentItem:ColumnLayout {
        RowLayout {
            Layout.fillWidth:true
            Label{text:"Tools";font.pixelSize:20;font.weight:Font.Medium;Layout.fillWidth:true}
            CanvasRailButton{services:toolLibrary.services;glyph:toolLibrary.services.glyphSet.close;label:"Close tools";onClicked:toolLibrary.close()}
        }
        RowLayout {
            Layout.fillWidth:true
            Label{text:qsTr("Pin to");color:toolLibrary.services.uiOnSurfaceVariant}
            ComboBox {
                objectName:"pinTarget"
                Accessible.name:qsTr("Pin tools to")
                Layout.fillWidth:true
                textRole:"name";valueRole:"id"
                model:toolLibrary.targets.concat({id:"+",name:qsTr("New group…")})
                currentIndex:Math.max(0,toolLibrary.targets.findIndex(t=>t.id===toolLibrary.target))
                onActivated:index=>{
                    const id=model[index].id
                    toolLibrary.services.arrangeGroup(id==="+"?toolLibrary.services.addSidebarGroup():id)
                }
            }
            Button {
                objectName:"arrangeSidebar"
                text:qsTr("Arrange");implicitHeight:toolLibrary.services.touchTarget
                onClicked:{toolLibrary.close();toolLibrary.arrangePanel.open()}
            }
        }
        Label {
            Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:12
            color:toolLibrary.services.uiOnSurfaceVariant
            text:qsTr("Drag tools in the sidebar to move them. Drop one on another to make a group, hold a group to look inside.")
        }
        TextField {
            objectName:"sidebarGroupName"
            visible:toolLibrary.target!==""
            Layout.fillWidth:true
            placeholderText:qsTr("Group name")
            maximumLength:24
            text:toolLibrary.targets.find(t=>t.id===toolLibrary.target)?.name||""
            onEditingFinished:toolLibrary.services.renameSidebarGroup(toolLibrary.target,text)
        }
        RowLayout {
            Layout.fillWidth:true
            TextField {
                id:toolSearch
                objectName:"toolSearchField"
                placeholderText:"Find a tool"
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
            id:categoryScroll
            objectName:"toolCategoryScroll"
            visible:!toolLibrary.query.trim()
            Layout.fillWidth:true
            Layout.preferredHeight:Math.min(144,categoryFlow.implicitHeight)
            clip:true
            contentWidth:availableWidth


            Flow {
                id:categoryFlow
                width:categoryScroll.availableWidth-8
                spacing:4
                Repeater {
                    model:toolLibrary.services.groups()
                    delegate:Button {
                        id:categoryButton
                        required property var modelData
                        objectName:"tool-category-"+modelData
                        text:ToolLabels.group(toolLibrary.editor.tools.find(t=>t.group?.label===modelData)||{})||modelData
                        highlighted:toolLibrary.services.toolGroup===modelData
                        implicitHeight:toolLibrary.services.touchTarget
                        implicitWidth:Math.min(categoryFlow.width,Math.max(52,categoryLabel.implicitWidth+22))
                        Accessible.checkable:true
                        Accessible.checked:highlighted
                        contentItem:Label {
                            id:categoryLabel
                            text:categoryButton.text
                            color:toolLibrary.services.uiOnSurface
                            horizontalAlignment:Text.AlignHCenter
                            verticalAlignment:Text.AlignVCenter
                            wrapMode:Text.WordWrap
                        }
                        background:Rectangle {
                            radius:10
                            color:categoryButton.highlighted?toolLibrary.services.uiSelected:toolLibrary.services.uiContainer
                            border.width:categoryButton.activeFocus?2:0
                            border.color:toolLibrary.services.uiFocus
                            Rectangle {
                                anchors.fill:parent;radius:parent.radius
                                color:toolLibrary.services.uiOnSurface
                                opacity:categoryButton.down?0.12:categoryButton.hovered?0.08:0
                            }
                        }
                        onClicked:{toolLibrary.services.toolGroup=modelData;toolLibrary.query="";toolSearch.text=""}
                    }
                }
            }
        }
        RowLayout {
            id:libraryModeBar
            objectName:"libraryGeometryModes"
            readonly property var modes:ToolLabels.geometryModes(toolLibrary.editor.tools)
            visible:toolLibrary.services.toolGroup==="Geometry"&&!toolLibrary.query.trim()&&modes.length>1
            Layout.fillWidth:true
            spacing:4
            ButtonGroup{id:libraryGeometryGroup}
            Repeater {
                model:libraryModeBar.modes
                delegate:Button {
                    required property string modelData
                    objectName:"libraryGeometryMode-"+modelData
                    Layout.fillWidth:true
                    text:toolLibrary.services.geometryModeLabel(modelData)
                    checkable:true
                    checked:toolLibrary.services.geometryMode===modelData
                    ButtonGroup.group:libraryGeometryGroup
                    onClicked:toolLibrary.services.selectGeometryMode(modelData)
                }
            }
        }
        Button {
            objectName:"pinCatalogGroup"
            visible:!toolLibrary.target&&!!toolLibrary.catalogGroup&&!toolLibrary.query.trim()
            readonly property bool pinned:!!SidebarEntries.find(toolLibrary.services.sidebarEntries,toolLibrary.catalogGroup?.id)
            Layout.fillWidth:true;implicitHeight:toolLibrary.services.touchTarget
            text:(pinned?qsTr("Unpin the whole group %1"):qsTr("Pin the whole group %1")).arg(toolLibrary.services.toolGroup)
            onClicked:toolLibrary.services.toggleGroupPin(toolLibrary.catalogGroup.id)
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
            text:"No matching tools. Try another name."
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
                columns:Math.max(2,Math.floor(width/118))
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
                        readonly property string groupCaption:ToolLabels.geometry(modelData)
                            ? toolLibrary.services.geometryModeLabel(ToolLabels.geometry(modelData)) : ToolLabels.group(modelData)
                        readonly property bool showGroup:(searching||toolLibrary.services.toolGroup==="All")&&
                            !!groupCaption&&groupCaption.toLowerCase()!==caption.toLowerCase()
                        color:selected?toolLibrary.services.uiSelected:toolLibrary.services.uiContainer
                        border.color:selected?toolLibrary.services.uiFocus:toolLibrary.services.uiOutline
                        ToolButton {
                            id:tileAction
                            objectName:"library-tool-"+toolTile.modelData.id
                            anchors.left:parent.left;anchors.right:parent.right
                            anchors.bottom:parent.bottom;anchors.top:tilePin.bottom
                            padding:4
                            Accessible.name:toolTile.showGroup?ToolLabels.qualified(toolTile.modelData,toolTile.caption):toolTile.caption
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
                                        objectName:"library-group-"+toolTile.modelData.id
                                        visible:toolTile.showGroup
                                        width:parent.width
                                        horizontalAlignment:Text.AlignHCenter
                                        elide:Text.ElideRight;text:toolTile.groupCaption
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
