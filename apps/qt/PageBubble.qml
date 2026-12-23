import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "PageStyle.js" as PageStyle
import "SettingsSpacing.js" as SettingGap

// What can be done with one page, and the color, pattern and size of the page
// that is open. The page list and the quick menu show the same bubble.
Popup {
    id:bubble
    required property var services
    required property var editor
    required property var notebook
    required property var renameDialog
    required property var sizePanel
    required property var paperPanel
    objectName:"pageBubble"
    parent:bubble.services.contentItem
    property string pageId:""
    // "menu", "color", "ink", "pattern" or "size"
    property string section:"menu"
    property bool fromMenu:false
    property real anchorY:0
    readonly property var page:bubble.notebook.pages.find(p=>p.id===pageId)||({})
    readonly property bool editable:bubble.notebook.canManage
    readonly property var style:bubble.services.paperStyle
    readonly property bool onRight:bubble.services.dockX<=0.5
    readonly property real edge:bubble.services.compactRailWidth+bubble.services.displayedSidebarExtent
    readonly property var headings:({color:qsTr("Page color"),ink:qsTr("Pattern color"),pattern:qsTr("Pattern"),size:qsTr("Page size")})
    function openFor(id,what,anchor) {
        const at=anchor.mapToItem(bubble.services.contentItem,0,anchor.height/2)
        anchorY=at.y
        pageId=id
        fromMenu=false
        section=what
        open()
    }
    // Color, pattern and size are shown on the page itself, so open it first.
    function showOnPage(what) {
        if(!bubble.editor.selectNotebookPage(pageId))return
        fromMenu=true
        section=what
    }
    function run(action) { const id=pageId;close();action(id) }
    width:Math.min(section==="menu"?232:276,bubble.services.width-16)
    height:Math.min(content.implicitHeight+topPadding+bottomPadding,bubble.services.safeHeight)
    x:Math.max(8,Math.min(bubble.services.width-width-8,onRight?edge+10:bubble.services.width-edge-width-10))
    y:Math.max(bubble.services.safeMargin,Math.min(bubble.services.contentHeight-bubble.services.safeBottomMargin-height,anchorY-Math.min(height/2,72)))
    padding:8
    modal:false;focus:true
    closePolicy:Popup.CloseOnEscape|Popup.CloseOnPressOutside
    onClosed:bubble.services.focusCanvas()
    background:Item {
        Rectangle {
            width:14;height:14;rotation:45
            x:bubble.onRight?-7:parent.width-7
            y:Math.max(12,Math.min(parent.height-26,bubble.anchorY-bubble.y-7))
            color:bubble.services.uiSurface;border.color:bubble.services.uiOutline
        }
        Rectangle {
            anchors.fill:parent
            radius:bubble.services.panelRadius;color:bubble.services.uiSurface;border.color:bubble.services.uiOutline
        }
        Rectangle {
            // Opens the outline toward the page it belongs to.
            width:3;height:18
            x:bubble.onRight?0:parent.width-3
            y:Math.max(10,Math.min(parent.height-28,bubble.anchorY-bubble.y-9))
            color:bubble.services.uiSurface
        }
    }
    component Entry: CanvasUtilityRow {services:bubble.services;enabled:bubble.editable;leftPadding:12;rightPadding:12}
    component Divider: Rectangle {Layout.fillWidth:true;implicitHeight:1;color:bubble.services.uiOutline;opacity:.6}
    component Choice: Button {
        id:choice
        property bool chosen:false
        Layout.fillWidth:true;Layout.preferredWidth:1
        implicitHeight:bubble.services.touchTarget
        leftPadding:2;rightPadding:2
        enabled:bubble.editable
        Accessible.checkable:true;Accessible.checked:chosen
        contentItem:Label{text:choice.text;color:bubble.services.uiOnSurface;font.pixelSize:13;elide:Text.ElideRight
            horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter}
        background:Rectangle{radius:8;color:choice.chosen?bubble.services.uiSelected:choice.down?bubble.services.uiContainer:"transparent"
            border.width:choice.chosen||choice.visualFocus?2:1;border.color:choice.chosen||choice.visualFocus?bubble.services.uiFocus:bubble.services.uiOutline}
    }
    contentItem:CanvasScrollView {
        id:scroller
        clip:true
        contentWidth:availableWidth
        ColumnLayout {
            id:content
            width:scroller.availableWidth
            spacing:2
            RowLayout {
                visible:bubble.section!=="menu"
                Layout.fillWidth:true
                Layout.leftMargin:bubble.fromMenu?0:8
                CanvasRailButton {
                    services:bubble.services
                    visible:bubble.fromMenu
                    glyph:bubble.services.glyphSet.chevronLeft;label:qsTr("Back")
                    onClicked:bubble.section="menu"
                }
                Label{text:bubble.headings[bubble.section]||"";font.pixelSize:15;font.weight:Font.DemiBold;Layout.fillWidth:true
                    Layout.minimumHeight:bubble.fromMenu?0:36;verticalAlignment:Text.AlignVCenter}
            }
            ColumnLayout {
                visible:bubble.section==="menu"
                spacing:0
                Entry{objectName:"pageMenuColor";text:qsTr("Color");disclosure:true;onClicked:bubble.showOnPage("color")}
                Entry{objectName:"pageMenuPattern";text:qsTr("Pattern");disclosure:true;onClicked:bubble.showOnPage("pattern")}
                Entry{objectName:"pageMenuSize";text:qsTr("Size");disclosure:true;onClicked:bubble.showOnPage("size")}
                Entry{objectName:"pageMenuHidden";text:qsTr("Hidden");boxed:true;ticked:!!bubble.page.hidden
                    Accessible.description:qsTr("Leave this page out when turning pages and exporting the notebook.")
                    onClicked:bubble.editor.setNotebookPagesHidden([bubble.pageId],!ticked)}
                Entry{objectName:"pageMenuBookmark";text:qsTr("Bookmark");boxed:true;ticked:!!bubble.page.bookmarked
                    onClicked:bubble.editor.setNotebookPageBookmarked(bubble.pageId,!ticked)}
                Divider{}
                Entry{objectName:"pageMenuRename";text:qsTr("Rename…");onClicked:bubble.run(id=>bubble.renameDialog.openFor(id))}
                Entry{objectName:"pageMenuDuplicate";text:qsTr("Duplicate");onClicked:bubble.run(id=>bubble.editor.duplicateNotebookPage(id))}
                Entry{objectName:"pageMenuCopy";text:qsTr("Copy");onClicked:bubble.run(id=>bubble.editor.copyNotebookPages([id]))}
                Entry{objectName:"pageMenuCut";text:qsTr("Cut");enabled:bubble.editable&&bubble.notebook.pages.length>1
                    onClicked:bubble.run(id=>bubble.notebook.cut([id]))}
                Entry{objectName:"pageMenuPaste";text:qsTr("Paste after");visible:bubble.notebook.canPaste
                    onClicked:bubble.run(id=>bubble.editor.pasteNotebookPages(id))}
                Divider{}
                Entry{objectName:"pageMenuDelete";text:qsTr("Delete");enabled:bubble.editable&&bubble.notebook.pages.length>1
                    onClicked:bubble.run(id=>bubble.editor.removeNotebookPages([id]))}
            }
            ColumnLayout {
                id:colors
                visible:bubble.section==="color"||bubble.section==="ink"
                readonly property bool ink:bubble.section==="ink"
                // Without a color of its own the paper follows the theme and the pattern the paper.
                readonly property bool own:ink?!!bubble.style.ink:!!bubble.editor.documentPaint.catalog?.paper
                readonly property string current:String(ink?bubble.style.mark:bubble.services.previewPaper)
                function apply(rgb) {
                    if(ink){bubble.services.applyPaperStyle(Object.assign({},bubble.style,{ink:rgb}),false);return}
                    const draft=bubble.services.paintDraft()
                    draft.paper=rgb?{slot:null,fallback:rgb}:null
                    bubble.editor.setDocumentPaint(draft)
                }
                Choice {
                    objectName:"pageColorAutomatic"
                    Layout.leftMargin:4;Layout.rightMargin:4
                    text:colors.ink?qsTr("Match the page"):qsTr("Match the theme")
                    chosen:!colors.own
                    onClicked:colors.apply(null)
                }
                Flow {
                    id:swatches
                    Layout.fillWidth:true;Layout.margins:4
                    spacing:4
                    readonly property int columns:6
                    readonly property real cell:Math.floor((width-(columns-1)*spacing)/columns)
                    Repeater {
                        model:bubble.visible?bubble.services.pageColors(colors.ink):[]
                        delegate:ToolButton {
                            id:swatchButton
                            required property int index
                            required property var modelData
                            readonly property bool chosen:colors.own&&modelData[0].toLowerCase()===colors.current.toLowerCase()
                            objectName:"pageColor-"+index
                            width:swatches.cell;height:width;padding:0
                            enabled:bubble.editable
                            Accessible.name:modelData[0];Accessible.checkable:true;Accessible.checked:chosen
                            background:Rectangle {
                                anchors.fill:parent;anchors.margins:2;radius:6
                                color:swatchButton.modelData[0]
                                border.width:swatchButton.chosen||swatchButton.visualFocus?3:1
                                border.color:swatchButton.chosen||swatchButton.visualFocus?bubble.services.uiFocus:bubble.services.uiOutline
                            }
                            onClicked:colors.apply(modelData[1])
                        }
                    }
                }
                Entry {
                    objectName:"pageColorCustom"
                    text:qsTr("Custom color…")
                    onClicked:{
                        const ink=colors.ink
                        bubble.services.pickColor(bubble.services.rgbOf(colors.current),Qt.rect(bubble.x,bubble.y,bubble.width,bubble.height),rgb=>{
                            bubble.section=ink?"ink":"color"
                            colors.apply(rgb)
                        })
                    }
                }
            }
            ColumnLayout {
                visible:bubble.section==="pattern"
                spacing:4
                Repeater {
                    model:PageStyle.patterns
                    delegate:ItemDelegate {
                        id:patternRow
                        required property int index
                        required property string modelData
                        readonly property bool chosen:bubble.style.pattern===index
                        objectName:"pagePattern-"+index
                        Layout.fillWidth:true
                        implicitHeight:bubble.services.touchTarget
                        enabled:bubble.editable
                        Accessible.name:modelData;Accessible.checkable:true;Accessible.checked:chosen
                        background:Rectangle{radius:8;color:patternRow.chosen?bubble.services.uiSelected:patternRow.down?bubble.services.uiContainer:"transparent"}
                        contentItem:RowLayout {
                            spacing:12
                            PaperSwatch {
                                implicitWidth:44;implicitHeight:34
                                paper:bubble.services.previewPaper;mark:bubble.style.mark;frame:bubble.services.uiOutline
                                pattern:patternRow.index;pitch:8
                            }
                            Label{text:patternRow.modelData;color:bubble.services.uiOnSurface;Layout.fillWidth:true}
                        }
                        onClicked:bubble.services.applyPaperStyle(Object.assign({},bubble.style,{pattern:index}),false)
                    }
                }
                RowLayout {
                    visible:bubble.style.pattern>0
                    Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:4
                    Label{text:qsTr("Scale");color:bubble.services.uiOnSurface}
                    PatternScaleSlider{services:bubble.services;Layout.fillWidth:true;enabled:bubble.editable;objectName:"pagePatternScaleWide"}
                }
                Entry{visible:bubble.style.pattern>0;text:qsTr("Pattern color");disclosure:true;onClicked:bubble.section="ink"}
                Entry{objectName:"pagePatternMore";text:qsTr("Exact spacing…");onClicked:bubble.run(()=>bubble.paperPanel.begin())}
            }
            ColumnLayout {
                id:sizes
                visible:bubble.section==="size"
                spacing:6
                readonly property var current:bubble.notebook.pages[bubble.notebook.index]
                readonly property bool wide:PageStyle.landscape(current)
                GridLayout {
                    Layout.fillWidth:true
                    columns:3;columnSpacing:6;rowSpacing:6
                    Repeater {
                        model:PageStyle.sizes
                        delegate:Choice {
                            required property var modelData
                            objectName:"pageSize-"+modelData.label
                            text:modelData.label
                            chosen:PageStyle.sizeName(sizes.current)===modelData.label
                            onClicked:bubble.editor.setNotebookPageSize(PageStyle.sizeOptions(modelData,sizes.wide))
                        }
                    }
                }
                RowLayout {
                    visible:PageStyle.bounded(sizes.current)
                    Layout.fillWidth:true
                    spacing:6
                    Repeater {
                        model:[qsTr("Portrait"),qsTr("Landscape")]
                        delegate:Choice {
                            required property int index
                            required property string modelData
                            objectName:index?"pageLandscape":"pagePortrait"
                            text:modelData
                            chosen:sizes.wide===(index===1)
                            onClicked:if(!chosen)bubble.editor.setNotebookPageSize(PageStyle.turned([sizes.current.width_mm,sizes.current.height_mm],index===1))
                        }
                    }
                }
                Entry{objectName:"pageSizeCustom";text:qsTr("Custom size…");onClicked:bubble.run(()=>bubble.sizePanel.begin(false))}
                Label {
                    Layout.fillWidth:true;Layout.margins:8
                    wrapMode:Text.WordWrap;font.pixelSize:11;color:bubble.services.uiOnSurfaceVariant
                    text:qsTr("Ink stays where it is, also beyond a smaller edge.")
                }
            }
        }
    }
}
