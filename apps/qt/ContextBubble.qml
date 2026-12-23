import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

// What can be done at one place on the canvas.
Popup {
    id:contextBubble
    required property var services
    required property var editor
    required property var paperPanel
    required property var inspector
    required property var frames
    objectName:"canvasContextBubble"
    parent:contextBubble.services.contentItem
    property var sections:[]
    property point at:Qt.point(0,0)
    readonly property int pointerSize:9
    readonly property bool below:at.y+height+pointerSize<=contextBubble.services.contentHeight-contextBubble.services.safeBottomMargin ||
        at.y-height-pointerSize<contextBubble.services.safeMargin
    modal:false
    focus:true
    closePolicy:Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width:Math.min(296,contextBubble.services.width-16)
    height:Math.min(choices.implicitHeight+pointerSize+16,contextBubble.services.safeHeight)
    x:Math.max(8,Math.min(contextBubble.services.width-width-8,at.x-width/2))
    y:Math.max(contextBubble.services.safeMargin,Math.min(contextBubble.services.contentHeight-contextBubble.services.safeBottomMargin-height,
        below?at.y+pointerSize:at.y-height-pointerSize))
    topPadding:below?pointerSize+8:8
    bottomPadding:below?8:pointerSize+8
    leftPadding:8;rightPadding:8
    function openAt(items,position) {
        sections=items
        at=position
        open()
    }
    // Keep focus on the actual action controls in displayed order, even
    // across plugin sections. The same row receives keys and AT actions.
    function focusAction(current, step) {
        const rows=[]
        for (let section=0;section<contextSections.count;++section) {
            const actions=contextSections.itemAt(section).actions
            for (let i=0;i<actions.count;++i)
                rows.push(actions.itemAt(i))
        }
        if (!rows.length) return
        const index=rows.indexOf(current)
        rows[index<0?(step<0?rows.length-1:0):(index+step+rows.length)%rows.length]
            .forceActiveFocus(step<0?Qt.BacktabFocusReason:Qt.TabFocusReason)
    }
    function revealAction(row) {
        const viewport=contextScroll.contentItem as Flickable
        const y=row.mapToItem(choices,0,0).y
        const maxY=Math.max(0,viewport.contentHeight-viewport.height)
        if (y<viewport.contentY) viewport.contentY=Math.min(maxY,y)
        else if (y+row.height>viewport.contentY+viewport.height)
            viewport.contentY=Math.min(maxY,y+row.height-viewport.height)
    }
    onOpened: {
        contextScroll.contentItem.contentY=0
        Qt.callLater(()=>{if(opened)focusAction(null,1)})
    }
    onClosed:{
        sections=[]
        if(!contextBubble.inspector.visible)contextBubble.editor.forceActiveFocus()
        Qt.callLater(()=>{if(!visible)contextBubble.frames.releaseClipboardSnapshot()})
    }
    background:Item {
        Shape {
            x:Math.max(15,Math.min(contextBubble.width-31,contextBubble.at.x-contextBubble.x-8))
            y:contextBubble.below?0:parent.height
            width:16
            ShapePath {
                strokeColor:contextBubble.services.uiOutline
                fillColor:contextBubble.services.uiSurface
                startX:0;startY:contextBubble.below?contextBubble.pointerSize:-contextBubble.pointerSize
                PathLine{x:8;y:0}
                PathLine{x:16;y:contextBubble.below?contextBubble.pointerSize:-contextBubble.pointerSize}
            }
        }
        Rectangle {
            x:0;y:contextBubble.below?contextBubble.pointerSize:0
            width:parent.width;height:parent.height-contextBubble.pointerSize
            radius:contextBubble.services.panelRadius;color:contextBubble.services.uiSurface;border.color:contextBubble.services.uiOutline
        }
    }
    contentItem:CanvasScrollView {
        id:contextScroll
        clip:true
        contentWidth:availableWidth
        Accessible.role:Accessible.Grouping
        Accessible.name:qsTr("Context actions")

        ColumnLayout {
            id:choices
            width:contextBubble.availableWidth
            spacing:1
            Repeater {
                id:contextSections
                model:contextBubble.sections
                delegate:ColumnLayout {
                    id:section
                    Layout.fillWidth:true
                    spacing:1
                    required property var modelData
                    property alias actions:actionRows
                    CanvasUtilitySection {
                        services:contextBubble.services
                        text:section.modelData.menu.title
                        elide:Text.ElideRight
                        Accessible.role:Accessible.Heading
                        Accessible.name:text
                    }
                    Repeater {
                        id:actionRows
                        model:section.modelData.menu.choices
                        delegate:CanvasUtilityRow {
                            services:contextBubble.services
                            id:actionRow
                            objectName:modelData.pagePaper?"canvasPagePaperAction":"canvasContextAction"
                            required property var modelData
                            text:modelData.label
                            Accessible.role:Accessible.Button
                            Accessible.name:text
                            Accessible.description:section.modelData.menu.title
                            Accessible.focusable:true
                            onActiveFocusChanged:if(activeFocus)contextBubble.revealAction(actionRow)
                            Keys.onDownPressed:contextBubble.focusAction(actionRow,1)
                            Keys.onUpPressed:contextBubble.focusAction(actionRow,-1)
                            Keys.onTabPressed:contextBubble.focusAction(actionRow,1)
                            Keys.onBacktabPressed:contextBubble.focusAction(actionRow,-1)
                            Keys.onReturnPressed:click()
                            Keys.onEnterPressed:click()
                            onClicked:{
                                const tool=section.modelData.tool
                                const input=modelData.input
                                const choice=modelData
                                const slot=choice.clipboardSlot
                                const at=contextBubble.at
                                contextBubble.close()
                                if(choice.pagePaper){contextBubble.paperPanel.begin();return}
                                if(slot||choice.clipboardTool){
                                    contextBubble.services.applyPasteChoice(choice,at)
                                    return
                                }
                                if(choice.frameAction){
                                    contextBubble.frames.invokeFrameContext(choice,at)
                                    return
                                }
                                if(contextBubble.frames.invokeContext(tool,input,contextBubble.editor.mapToItem(null,at.x,at.y)))return
                                if(input.context==="properties")contextBubble.inspector.openFor(tool,input)
                                else contextBubble.editor.action(tool,input)
                            }
                        }
                    }
                }
            }
        }
    }
}
