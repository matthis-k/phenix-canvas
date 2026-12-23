import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "PageStyle.js" as PageStyle
import "SettingsSpacing.js" as SettingGap

// The open notebook. Wide it lists the pages, narrow it holds the settings of
// the page that is open. Everything beyond pages is one level down in "more".
CanvasDockPanel {
    id:panel
    required property var editor
    required property var explorer
    required property var bubble
    required property var sharePanel
    required property var savedViews
    required property var framesIndex
    required property var paletteManager
    required property var pagePalette
    required property var frames
    objectName:"notebookSidebar"
    desiredWidth:384
    minimumPanelWidth:panel.services.compactRailWidth+4
    // "pages", "more" or "resources"
    property string section:"pages"
    readonly property bool narrow:panel.services.displayedSidebarExtent<200
    padding:narrow?2:14
    property bool keepOpen:false
    // Files and resources need a tool that can place them.
    readonly property var importers:panel.editor.tools.filter(t=>t.file_input&&t.file_input.length)
    readonly property bool staysOpen:keepOpen&&panel.services.width>=1000

    readonly property var pages:panel.editor.notebookPages.pages||[]
    readonly property int index:pages.findIndex(p=>p.id===panel.editor.notebookPages.active)
    readonly property var current:pages[index]||({})
    readonly property bool canManage:index>=0&&!panel.editor.diagnosticRecording&&
        !panel.editor.fileImportBusy&&!panel.editor.pageExportBusy
    readonly property string positionLabel:index<0?"":qsTr("Page %1 of %2").arg(index+1).arg(pages.length)
    // Re-read whenever the pages change; copying announces itself that way.
    readonly property bool canPaste:pages.length>0&&panel.editor.canPasteNotebookPages()

    property string query:""
    property bool onlyBookmarks:false
    property bool showHidden:false
    readonly property int hiddenCount:pages.filter(p=>p.hidden).length
    readonly property var visiblePages:pages.filter((p,i)=>{
        if(onlyBookmarks&&!p.bookmarked)return false
        if(p.hidden&&!showHidden&&p.id!==panel.editor.notebookPages.active)return false
        const term=query.trim().toLowerCase()
        return !term||String(i+1)===term||String(p.title||"").toLowerCase().includes(term)
    })
    property bool selecting:false
    property var selected:[]
    property int removedCount:0

    function toggle(narrowly) {
        if(opened){close();return}
        section="pages"
        open()
        if(opened&&(narrowly??!!panel.editor.uiPreference("notebookNarrow",false)))setNarrow(true)
    }
    function setNarrow(value) {
        panel.services.resizeSidebar(value?minimumPanelWidth:Math.min(desiredWidth,panel.services.sidebarCapacity))
    }
    function openSection(name) {
        section=name
        if(!opened)open()
        setNarrow(false)
    }
    function select(id,on) {
        selecting=true
        selected=on?selected.filter(x=>x!==id).concat(id):selected.filter(x=>x!==id)
    }
    function endSelection() { selecting=false;selected=[] }
    function paste(after) { if(panel.editor.pasteNotebookPages(after))reveal() }
    function cut(ids) { return panel.editor.copyNotebookPages(ids)&&panel.editor.removeNotebookPages(ids) }
    function reveal() {
        const row=visiblePages.findIndex(p=>p.id===panel.editor.notebookPages.active)
        if(row>=0)pageList.positionViewAtIndex(row,ListView.Contain)
    }
    function step(delta) {
        if(!panel.editor.stepNotebookPage(delta))return false
        if(opened)reveal()
        return true
    }
    function addPage() {
        if(!panel.editor.continueNotebook())return
        query="";onlyBookmarks=false
        if(!staysOpen&&!narrow)close()
        else reveal()
    }
    function fit(widthOnly) {
        // The part of the canvas that no panel covers.
        const area=panel.services.pageArea()
        if(area.width>32&&area.height>32)panel.editor.fitNotebookPage(area,widthOnly)
    }
    // A page dropped in the list; with several selected they all go along.
    function reorder(id,target) {
        const ids=selecting&&selected.includes(id)?selected:[id]
        const from=visiblePages.findIndex(p=>p.id===id)
        const before=visiblePages[target>from?target+1:target]?.id||""
        Qt.callLater(()=>{if(opened)panel.editor.moveNotebookPages(ids,before)})
    }
    onOpenedChanged:{
        if(opened){
            keepOpen=!!panel.editor.uiPreference("keepPagesOpen",false)
            Qt.callLater(()=>{if(opened)reveal()})
        }else{
            endSelection();query="";onlyBookmarks=false
        }
    }
    onNarrowChanged:if(opened&&!panel.services.sidebarResizing)panel.editor.setUiPreference("notebookNarrow",narrow)
    onPagesChanged:if(selected.some(id=>!pages.some(p=>p.id===id)))selected=selected.filter(id=>pages.some(p=>p.id===id))
    Connections {
        target:panel.editor
        function onNotebookPagesRemoved(count){panel.removedCount=count;panel.endSelection();forget.restart()}
        function onNotebookChanged(){panel.removedCount=0;panel.endSelection()}
    }
    Timer{id:forget;interval:12000;onTriggered:panel.removedCount=0}

    component Action: CanvasRailButton {services:panel.services}
    component Entry: CanvasUtilityRow {services:panel.services}
    component Heading: CanvasUtilitySection {services:panel.services}

    contentItem:Item {
        // Narrow: the open page.
        CanvasScrollView {
            id:quick
            objectName:"pageQuickMenu"
            anchors.fill:parent
            visible:panel.narrow
            contentWidth:availableWidth
            component Quick: ToolButton {
                id:quickButton
                property string caption
                property Component preview
                Layout.fillWidth:true
                implicitHeight:72
                padding:4
                enabled:panel.canManage
                Accessible.name:caption
                background:Rectangle{radius:10;color:quickButton.down?panel.services.uiContainer:"transparent"
                    border.width:quickButton.visualFocus?2:0;border.color:panel.services.uiFocus}
                contentItem:ColumnLayout {
                    spacing:3
                    Loader{sourceComponent:quickButton.preview;Layout.preferredWidth:38;Layout.preferredHeight:38;Layout.alignment:Qt.AlignHCenter}
                    Label{text:quickButton.caption;font.pixelSize:11;color:panel.services.uiOnSurface;elide:Text.ElideRight
                        Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter}
                }
            }
            ColumnLayout {
                width:quick.availableWidth
                spacing:2
                Action {
                    objectName:"showNotebookPages"
                    Layout.fillWidth:true;implicitHeight:56;padding:2
                    stackedVariantLabel:true;compactRootLabel:true
                    glyph:panel.services.glyphSet.pages
                    label:qsTr("Show all pages");caption:panel.index<0?"":(panel.index+1)+" / "+panel.pages.length
                    onClicked:panel.setNarrow(false)
                }
                Quick {
                    objectName:"quickPageColor"
                    caption:qsTr("Page")
                    preview:Rectangle{radius:8;color:panel.services.previewPaper;border.color:panel.services.uiOutline;border.width:2}
                    onClicked:panel.bubble.openFor(panel.current.id,"color",this)
                }
                Quick {
                    objectName:"quickPatternColor"
                    visible:panel.services.paperStyle.pattern>0
                    caption:qsTr("Lines")
                    preview:Rectangle{radius:8;color:panel.services.paperStyle.mark;border.color:panel.services.uiOutline;border.width:2}
                    onClicked:panel.bubble.openFor(panel.current.id,"ink",this)
                }
                Quick {
                    objectName:"quickPattern"
                    caption:PageStyle.patterns[panel.services.paperStyle.pattern]||""
                    Accessible.name:qsTr("Pattern: %1").arg(caption)
                    preview:PaperSwatch {
                        paper:panel.services.previewPaper;mark:panel.services.paperStyle.mark;frame:panel.services.uiOutline
                        pattern:panel.services.paperStyle.pattern
                        pitch:4+PageStyle.scaleFraction(patternScale.distance)*18
                    }
                    onClicked:panel.bubble.openFor(panel.current.id,"pattern",this)
                }
                PatternScaleSlider {
                    id:patternScale
                    objectName:"quickPatternScale"
                    services:panel.services
                    visible:panel.services.paperStyle.pattern>0
                    enabled:panel.canManage
                    orientation:Qt.Vertical
                    Layout.alignment:Qt.AlignHCenter
                    Layout.preferredWidth:panel.services.touchTarget;Layout.preferredHeight:120
                }
                Label {
                    visible:patternScale.visible
                    objectName:"quickPatternScaleLabel"
                    text:PageStyle.millimetres(patternScale.distance)
                    font.pixelSize:11;color:panel.services.uiOnSurface
                    Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter
                    Layout.bottomMargin:6
                }
                Quick {
                    objectName:"quickPageSize"
                    caption:PageStyle.sizeName(panel.current)
                    Accessible.name:qsTr("Page size: %1").arg(caption)
                    preview:CanvasToolIcon{theme:panel.services;svg:panel.services.glyphSet.resize;width:30;height:30}
                    onClicked:panel.bubble.openFor(panel.current.id,"size",this)
                }
            }
        }

        ColumnLayout {
            anchors.fill:parent
            visible:!panel.narrow
            spacing:6
            RowLayout {
                Layout.fillWidth:true
                spacing:0
                Action {
                    visible:panel.section!=="pages"
                    objectName:"backToPages"
                    glyph:panel.services.glyphSet.chevronLeft;label:qsTr("Back to pages")
                    onClicked:panel.section=panel.section==="resources"?"more":"pages"
                }
                AbstractButton {
                    id:notebookName
                    objectName:"openNotebookSidebarButton"
                    visible:panel.section==="pages"
                    Layout.fillWidth:true;implicitHeight:panel.services.touchTarget
                    Accessible.name:qsTr("%1. Open another notebook").arg(panel.editor.notebookName)
                    background:Rectangle{radius:8;color:notebookName.down?panel.services.uiContainer:"transparent"
                        border.width:notebookName.visualFocus?2:0;border.color:panel.services.uiFocus}
                    contentItem:ColumnLayout {
                        spacing:0
                        RowLayout {
                            Label{objectName:"currentNotebookName";text:panel.editor.notebookName;font.pixelSize:21;font.weight:Font.Medium
                                color:panel.services.uiOnSurface;elide:Text.ElideRight;Layout.maximumWidth:notebookName.width-30}
                            CanvasToolIcon{theme:panel.services;svg:panel.services.glyphSet.smallDown;ink:panel.services.uiOnSurfaceVariant;width:18;height:18}
                            Item{Layout.fillWidth:true}
                        }
                        Label{text:panel.editor.notebookStatus;color:panel.services.uiOnSurfaceVariant;font.pixelSize:11;Layout.fillWidth:true;elide:Text.ElideRight}
                    }
                    onClicked:panel.explorer.showExplorer()
                }
                Label {
                    visible:panel.section!=="pages"
                    text:panel.section==="resources"?qsTr("Resources"):qsTr("More")
                    font.pixelSize:21;font.weight:Font.Medium;Layout.fillWidth:true
                }
                Action{glyph:panel.services.glyphSet.close;label:qsTr("Close panel");onClicked:panel.close()}
            }
            RowLayout {
                visible:panel.section==="pages"&&!panel.selecting
                Layout.fillWidth:true
                spacing:0
                Action{objectName:"selectNotebookPages";glyph:panel.services.glyphSet.select;label:qsTr("Select pages")
                    enabled:panel.canManage;onClicked:panel.selecting=true}
                Action{objectName:"shareNotebookButton";glyph:panel.services.glyphSet.share;label:qsTr("Share / Export")
                    enabled:!panel.editor.diagnosticRecording;onClicked:{panel.close();panel.sharePanel.begin()}}
                Action{objectName:"saveNotebookSidebarButton";glyph:panel.services.glyphSet.save;label:qsTr("Save notebook")
                    onClicked:panel.editor.saveWithInlineEdit()}
                Item{Layout.fillWidth:true}
                Action{objectName:"showPageQuickMenu";glyph:panel.services.glyphSet.adjustments;label:qsTr("Settings of the open page")
                    enabled:panel.canManage;onClicked:panel.setNarrow(true)}
                Action{objectName:"moreNotebookActionsButton";glyph:panel.services.glyphSet.more;label:qsTr("More notebook actions")
                    onClicked:panel.section="more"}
            }
            RowLayout {
                id:selectionBar
                objectName:"pageSelectionBar"
                visible:panel.section==="pages"&&panel.selecting
                Layout.fillWidth:true
                spacing:0
                readonly property bool usable:panel.canManage&&panel.selected.length>0
                readonly property bool removable:usable&&panel.selected.length<panel.pages.length
                readonly property bool allHidden:panel.selected.every(id=>panel.pages.find(p=>p.id===id)?.hidden)
                Action{glyph:panel.services.glyphSet.close;label:qsTr("End selection");objectName:"endPageSelection";onClicked:panel.endSelection()}
                Label{text:qsTr("%1 selected").arg(panel.selected.length);Layout.fillWidth:true;elide:Text.ElideRight;color:panel.services.uiOnSurface}
                Action{objectName:"copySelectedPages";glyph:panel.services.glyphSet.copy;label:qsTr("Copy selected pages");enabled:selectionBar.usable
                    onClicked:if(panel.editor.copyNotebookPages(panel.selected))panel.endSelection()}
                Action{objectName:"cutSelectedPages";glyph:panel.services.glyphSet.cut;label:qsTr("Cut selected pages");enabled:selectionBar.removable
                    onClicked:panel.cut(panel.selected)}
                Action{objectName:"hideSelectedPages";glyph:selectionBar.usable&&selectionBar.allHidden?panel.services.glyphSet.visible:panel.services.glyphSet.hidden
                    label:selectionBar.allHidden?qsTr("Show selected pages"):qsTr("Hide selected pages");enabled:selectionBar.usable
                    onClicked:if(panel.editor.setNotebookPagesHidden(panel.selected,!selectionBar.allHidden))panel.endSelection()}
                Action{objectName:"deleteSelectedPages";glyph:panel.services.glyphSet.trash;label:qsTr("Delete selected pages");enabled:selectionBar.removable
                    onClicked:panel.editor.removeNotebookPages(panel.selected)}
            }
            RowLayout {
                visible:panel.section==="pages"
                Layout.fillWidth:true
                spacing:2
                TextField {
                    objectName:"pageSearch"
                    Layout.fillWidth:true
                    implicitHeight:panel.services.touchTarget
                    leftPadding:40
                    placeholderText:qsTr("Page name or number")
                    Accessible.name:placeholderText
                    text:panel.query
                    onTextEdited:panel.query=text
                    // One result is what was looked for.
                    onAccepted:if(panel.visiblePages.length&&panel.query.trim())pageList.pick(panel.visiblePages[0].id)
                    CanvasToolIcon{theme:panel.services;svg:panel.services.glyphSet.search;ink:panel.services.uiOnSurfaceVariant
                        x:10;anchors.verticalCenter:parent.verticalCenter}
                }
                Action {
                    id:filterButton
                    objectName:"filterNotebookPages"
                    glyph:panel.services.glyphSet.filter;label:qsTr("Filter pages")
                    checked:panel.onlyBookmarks||panel.showHidden
                    onClicked:filterMenu.open()
                    Menu {
                        id:filterMenu
                        y:filterButton.height
                        MenuItem{objectName:"showBookmarkedPages";text:qsTr("Only bookmarks");checkable:true;checked:panel.onlyBookmarks
                            onTriggered:{panel.onlyBookmarks=checked;panel.reveal()}}
                        MenuItem{objectName:"showHiddenPages";text:qsTr("Show hidden pages");checkable:true;checked:panel.showHidden
                            onTriggered:panel.showHidden=checked}
                    }
                }
            }
            Label {
                objectName:"emptyPageList"
                visible:panel.section==="pages"&&!panel.visiblePages.length
                Layout.fillWidth:true;wrapMode:Text.WordWrap;color:panel.services.uiOnSurfaceVariant
                text:panel.query.trim()?qsTr("No page has this name or number."):qsTr("No bookmarked pages. Tap … on a page to bookmark it.")
            }
            Item {
                visible:panel.section==="pages"
                Layout.fillWidth:true;Layout.fillHeight:true
                NotebookPageList {
                    id:pageList
                    objectName:"notebookPageList"
                    anchors.fill:parent
                    services:panel.services;editor:panel.editor;pages:panel
                    presenting:panel.opened&&!panel.narrow&&panel.section==="pages"
                    // The last row can scroll clear of the round button.
                    footer:Item{width:1;height:76}
                    function pick(id) {
                        if(!panel.editor.selectNotebookPage(id))return
                        if(!panel.staysOpen)panel.close()
                    }
                    onPagePicked:id=>pick(id)
                    onMenuRequested:(id,anchor)=>panel.bubble.openFor(id,"menu",anchor)
                    onEmptyHeld:(x,y)=>{if(!panel.selecting&&panel.canManage)pasteMenu.popup(pageList,x,y)}
                }
                Menu {
                    id:pasteMenu
                    MenuItem{objectName:"pasteAtEnd";enabled:panel.canPaste
                        text:panel.canPaste?qsTr("Paste pages at the end"):qsTr("No copied pages to paste")
                        onTriggered:panel.paste(panel.pages[panel.pages.length-1].id)}
                }
                RoundButton {
                    id:addButton
                    objectName:"quickNotebookPage"
                    visible:!panel.selecting
                    anchors.right:parent.right;anchors.bottom:parent.bottom
                    anchors.rightMargin:4;anchors.bottomMargin:4
                    width:60;height:60
                    enabled:panel.canManage
                    Accessible.name:qsTr("Add a page like this one")
                    Accessible.description:qsTr("Press and hold for another size or to paste pages.")
                    background:Rectangle{radius:30;color:addButton.enabled?panel.services.uiPrimary:panel.services.uiContainer
                        opacity:addButton.down?.85:1;border.width:addButton.visualFocus?3:0;border.color:panel.services.uiOnSurface}
                    contentItem:Item{CanvasToolIcon{anchors.centerIn:parent;width:28;height:28;theme:panel.services
                        svg:panel.services.glyphSet.add;ink:panel.services.uiSurface}}
                    onClicked:panel.addPage()
                    onPressAndHold:addMenu.open()
                    Menu {
                        id:addMenu
                        objectName:"addPageMenu"
                        x:addButton.width-width;y:-height-4
                        MenuItem{text:qsTr("Page like this one");onTriggered:panel.addPage()}
                        MenuItem{objectName:"addNotebookPageButton";text:qsTr("Choose a size…");onTriggered:panel.bubble.sizePanel.begin(true)}
                        MenuItem{objectName:"pasteNotebookPages";text:qsTr("Paste after this page");enabled:panel.canPaste
                            onTriggered:panel.paste(panel.current.id)}
                    }
                }
            }
            Rectangle {
                objectName:"removedPagesNotice"
                visible:panel.section==="pages"&&panel.removedCount>0
                Layout.fillWidth:true
                implicitHeight:panel.services.touchTarget
                radius:8;color:panel.services.uiContainer
                RowLayout {
                    anchors.fill:parent;anchors.leftMargin:12;spacing:4
                    Label{Layout.fillWidth:true;elide:Text.ElideRight;color:panel.services.uiOnSurface
                        text:panel.removedCount===1?qsTr("Page removed"):qsTr("%1 pages removed").arg(panel.removedCount)}
                    Button{objectName:"restoreNotebookPages";flat:true;text:qsTr("Undo");implicitHeight:panel.services.touchTarget
                        onClicked:if(panel.editor.restoreNotebookPages()){panel.removedCount=0;panel.reveal()}}
                }
            }
            AbstractButton {
                id:hiddenNote
                visible:panel.section==="pages"&&panel.hiddenCount>0&&!panel.showHidden&&!panel.onlyBookmarks&&!panel.query.trim()
                Layout.fillWidth:true;implicitHeight:32
                contentItem:Label{text:panel.hiddenCount===1?qsTr("1 hidden page · Show"):qsTr("%1 hidden pages · Show").arg(panel.hiddenCount)
                    font.pixelSize:12;color:panel.services.uiPrimary;verticalAlignment:Text.AlignVCenter}
                onClicked:panel.showHidden=true
            }
            Loader {
                objectName:"notebookResourceLibrary"
                visible:panel.section==="resources"
                Layout.fillWidth:true;Layout.fillHeight:true
                active:panel.opened&&visible
                sourceComponent:panel.frames.notebookResources
            }
            CanvasScrollView {
                id:more
                objectName:"notebookMore"
                visible:panel.section==="more"
                Layout.fillWidth:true;Layout.fillHeight:true
                clip:true;contentWidth:availableWidth
                ColumnLayout {
                    width:more.availableWidth
                    spacing:2
                    Heading{text:qsTr("VIEW")}
                    Entry{objectName:"fitNotebookPage";text:qsTr("Fit page");visible:PageStyle.bounded(panel.current);enabled:panel.canManage;onClicked:panel.fit(false)}
                    Entry{objectName:"fitNotebookWidth";text:qsTr("Fit width");visible:PageStyle.bounded(panel.current);enabled:panel.canManage;onClicked:panel.fit(true)}
                    Entry{objectName:"openSavedViews";text:qsTr("Saved views");disclosure:true;onClicked:panel.savedViews.open()}
                    Entry{objectName:"openFramesIndex";text:qsTr("Frames");disclosure:true;onClicked:panel.framesIndex.begin()}
                    Entry{objectName:"keepPagesOpen";text:qsTr("Keep the page list open");boxed:true;ticked:panel.keepOpen
                        visible:panel.services.width>=1000
                        onClicked:{panel.keepOpen=!ticked;panel.editor.setUiPreference("keepPagesOpen",panel.keepOpen)}}
                    Heading{text:qsTr("CONTENT");visible:panel.importers.length>0}
                    Repeater {
                        model:panel.importers
                        delegate:Entry {
                            required property var modelData
                            objectName:modelData.file_input.includes("application/pdf")?"importPdfNotebookButton":""
                            enabled:!panel.editor.fileImportBusy&&!panel.editor.pageExportBusy
                            text:modelData.label+"…"
                            onClicked:{panel.close();panel.services.openTool(modelData,null)}
                        }
                    }
                    Entry{objectName:"notebookResourcesTab";text:qsTr("Resources");visible:panel.importers.length>0;disclosure:true;onClicked:panel.section="resources"}
                    Repeater {
                        model:panel.frames.actions
                        delegate:Entry {
                            required property var modelData
                            objectName:modelData.id
                            visible:modelData.notebookTab!=="media"
                            text:modelData.label
                            enabled:!panel.editor.diagnosticRecording
                            onClicked:{panel.close();panel.frames.invokeAction(modelData.slot,modelData.id)}
                        }
                    }
                    Heading{text:qsTr("COLORS")}
                    Entry{objectName:"paperSettingsButton";text:qsTr("Paper of the open page");disclosure:true;onClicked:{panel.close();panel.bubble.paperPanel.begin()}}
                    Entry{objectName:"notebookPalettesButton";text:qsTr("Palettes · Manage swatches");disclosure:true;onClicked:{panel.close();panel.paletteManager.begin(false)}}
                    Entry{objectName:"documentPalettesButton";text:qsTr("Document colors · Linked swatches");Accessible.name:qsTr("Document colors");disclosure:true
                        onClicked:{panel.close();panel.pagePalette.begin()}}
                    Entry{text:qsTr("Undo");visible:panel.services.width<400;enabled:panel.editor.canUndo;onClicked:{panel.close();panel.editor.undo()}}
                    Entry{text:qsTr("Redo");visible:panel.services.width<400;enabled:panel.editor.canRedo;onClicked:{panel.close();panel.editor.redo()}}
                }
            }
        }
    }
}
