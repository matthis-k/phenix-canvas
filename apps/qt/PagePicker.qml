import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// The pages of the open notebook: filter, rearrange, add and present.
ColumnLayout {
    id:pagePicker
    required property var services
    required property var editor
    required property var renameDialog
    required property var sizePanel
    required property var statusStrip
    required property var notebookMenu
    objectName:"notebookPagePicker"
    readonly property bool opened:pagePicker.notebookMenu.opened&&pagePicker.notebookMenu.notebookHome
    readonly property bool staysOpen:keepOpen&&pagePicker.services.width>=1000
    visible:pagePicker.notebookMenu.notebookHome
    Layout.fillWidth:true
    Layout.fillHeight:true
    spacing:SettingGap.related
    property bool keepOpen:false
    property bool onlyBookmarks:false
    property bool enteringPage:false
    property string returnPageId:""
    readonly property int returnPageIndex:pages.findIndex(p=>p.id===returnPageId)
    readonly property bool canManage:index>=0&&!pagePicker.editor.diagnosticRecording&&
        !pagePicker.editor.fileImportBusy&&!pagePicker.editor.pageExportBusy
    readonly property bool canJump:canManage&&pages.length>1
    readonly property var visiblePages:onlyBookmarks ? pages.filter(p=>p.bookmarked) : pages
    readonly property int bookmarkCount:pages.filter(p=>p.bookmarked).length
    readonly property var pages:pagePicker.editor.notebookPages.pages||[]
    readonly property int index:pages.findIndex(p=>p.id===pagePicker.editor.notebookPages.active)
    readonly property bool boundedPage:index>=0&&pages[index].width_mm>0&&pages[index].height_mm>0
    readonly property string positionLabel:index<0?"":qsTr("Page %1 of %2").arg(index+1).arg(pages.length)
    onOpenedChanged:{
        if(opened){
            keepOpen=!!pagePicker.editor.uiPreference("keepPagesOpen",false)
            Qt.callLater(()=>{if(opened)revealActivePage()})
        }else{
            onlyBookmarks=false;enteringPage=false
        }
    }
    function close(){if(opened)pagePicker.notebookMenu.close()}
    Connections{
        target:pagePicker.editor
        function onNotebookChanged(){
            pagePicker.returnPageId=""
            pagePicker.enteringPage=false
        }
    }
    function beginJump(){
        if(!canJump)return
        pageNumberInput.clear()
        enteringPage=true
        pageNumberInput.forceActiveFocus()
    }
    function endJump(){
        enteringPage=false
        openPageJump.forceActiveFocus()
    }
    function jumpTo(index){
        if(!canJump||index<0||index>=pages.length)return
        const current=pagePicker.editor.notebookPages.active
        const target=pages[index].id
        if(target===current){endJump();return}
        if(pagePicker.editor.selectNotebookPage(target)){
            returnPageId=current
            revealActivePage()
            endJump()
        }
    }
    function returnFromJump(){
        if(!canJump||returnPageIndex<0||returnPageIndex===index)return
        if(pagePicker.editor.selectNotebookPage(returnPageId)){
            returnPageId=""
            revealActivePage()
            endJump()
        }
    }
    function revealActivePage(){
        const row=visiblePages.findIndex(p=>p.id===pagePicker.editor.notebookPages.active)
        if(row>=0)notebookPageList.positionViewAtIndex(row,ListView.Contain)
    }
    function step(delta){
        if(!pagePicker.editor.stepNotebookPage(delta))return false
        if(opened)revealActivePage()
        return true
    }
    function fit(widthOnly){
        // Page tools live in the attached sidebar. Use its rendered
        // extent (including either side or a horizontal dock), not its
        // requested layout width.
        const top=Math.max(pagePicker.services.safeMargin,pagePicker.services.guidanceTop+
            (pagePicker.statusStrip.visible?pagePicker.statusStrip.height+pagePicker.services.guidanceContentInset:0))
        let bottom=pagePicker.editor.height-pagePicker.services.safeBottomMargin
        if(dock&&dock.visible&&!sideDock&&dock.y>pagePicker.services.safeMargin)
            bottom=Math.min(bottom,dock.y)
        const width=pagePicker.services.guidanceRight-pagePicker.services.guidanceLeft
        if(width>32&&bottom-top>32)
            pagePicker.editor.fitNotebookPage(Qt.rect(pagePicker.services.guidanceLeft,top,width,bottom-top),widthOnly)
    }
    function reorder(source,destination){
        const target=pages[destination]?.id
        if(target&&target!==source)Qt.callLater(()=>{
            if(opened&&!onlyBookmarks&&pagePicker.editor.moveNotebookPage(source,target)){
                const next=pages.findIndex(p=>p.id===source)
                if(next>=0)notebookPageList.positionViewAtIndex(next,ListView.Contain)
            }
        })
    }
    function sheetLabel(page){
        if(!(page.width_mm>0))return "Infinite canvas"
        const sizes=[[841,1189],[594,841],[420,594],[297,420],[210,297],
            [148,210],[105,148],[74,105],[52,74],[37,52],[26,37]]
        const w=Math.min(page.width_mm,page.height_mm)
        const h=Math.max(page.width_mm,page.height_mm)
        const iso=sizes.findIndex(pair=>pair[0]===w&&pair[1]===h)
        return iso<0?page.width_mm+" × "+page.height_mm+" mm":
            "A"+iso+(page.width_mm>page.height_mm?" landscape":" portrait")
    }
    RowLayout {
        Layout.fillWidth:true
        Label {
            text:qsTr("Pages")
            Layout.fillWidth:true
            font.pixelSize:15
            font.weight:Font.DemiBold
        }
        Button {
            objectName:"quickNotebookPage"
            text:qsTr("Add matching")
            Accessible.name:qsTr("Add matching page")
            implicitHeight:pagePicker.services.touchTarget
            enabled:pagePicker.canManage
            onClicked:if(pagePicker.editor.continueNotebook()){
                if(pagePicker.staysOpen)pagePicker.revealActivePage()
                else pagePicker.notebookMenu.close()
            }
        }
        CanvasRailButton {
            services:pagePicker.services
            objectName:"addNotebookPageButton"
            glyph:pagePicker.services.glyphSet.add
            label:qsTr("Add page")
            enabled:pagePicker.canManage
            onClicked:pagePicker.sizePanel.begin(true)
        }
    }
    RowLayout {
        Layout.fillWidth:true
        CheckBox {
            objectName:"showBookmarkedPages"
            text:qsTr("Bookmarks (%1)").arg(pagePicker.bookmarkCount)
            checked:pagePicker.onlyBookmarks
            implicitHeight:pagePicker.services.touchTarget
            Accessible.description:qsTr("Show only bookmarked pages.")
            onToggled:{
                pagePicker.onlyBookmarks=checked
                pagePicker.revealActivePage()
            }
        }
        Item{Layout.fillWidth:true}
        CheckBox {
            objectName:"keepPagesOpen"
            text:qsTr("Keep open")
            Accessible.name:qsTr("Keep pages open")
            Accessible.description:qsTr("Keep the Notebook sidebar open while switching pages.")
            visible:pagePicker.services.width>=1000
            checked:pagePicker.keepOpen
            implicitHeight:pagePicker.services.touchTarget
            onToggled:{pagePicker.keepOpen=checked;pagePicker.editor.setUiPreference("keepPagesOpen",checked)}
        }
        CanvasRailButton {
            services:pagePicker.services
            objectName:"bookmarkCurrentPage"
            glyph:pagePicker.services.glyphSet.bookmark
            readonly property bool marked:pagePicker.pages[pagePicker.index]?.bookmarked ?? false
            checkable:true;checked:marked
            label:marked?qsTr("Remove bookmark from current page"):qsTr("Bookmark current page")
            enabled:pagePicker.canManage
            onClicked:pagePicker.editor.setNotebookPageBookmarked(pagePicker.editor.notebookPages.active,checked)
        }
    }
    Label{
        objectName:"emptyPageBookmarks"
        text:qsTr("No bookmarked pages. Bookmark the current page or uncheck Bookmarks to show all pages.")
        visible:pagePicker.onlyBookmarks&&!pagePicker.visiblePages.length
        Layout.fillWidth:true
        wrapMode:Text.WordWrap
        color:pagePicker.services.uiOnSurfaceVariant
    }
    NotebookPageList {
        services:pagePicker.services
        editor:pagePicker.editor
        pages:pagePicker
        id:notebookPageList
        objectName:"notebookPageList"
        Layout.fillWidth:true
        Layout.fillHeight:true
        presenting:pagePicker.opened
        onPagePicked:if(!pagePicker.staysOpen)pagePicker.notebookMenu.close()
    }
    RowLayout {
        Layout.fillWidth:true
        CanvasRailButton{
            services:pagePicker.services
            objectName:"previousNotebookPage";glyph:pagePicker.services.glyphSet.chevronLeft;label:qsTr("Previous page")
            enabled:pagePicker.canJump&&pagePicker.index>0;onClicked:pagePicker.step(-1)
        }
        ColumnLayout {
            Layout.fillWidth:true
            spacing:1
            Button{
                id:openPageJump
                objectName:"openPageJump"
                text:pagePicker.positionLabel
                Accessible.name:qsTr("%1. Go to page").arg(text)
                Layout.fillWidth:true
                implicitHeight:pagePicker.services.touchTarget
                enabled:pagePicker.canJump
                checked:pagePicker.enteringPage
                onClicked:if(pagePicker.enteringPage)pagePicker.endJump();else pagePicker.beginJump()
            }
            Label{
                visible:pagePicker.editor.threeFingerPageSwipe
                text:qsTr("3 fingers: ← next · → previous");font.pixelSize:11
                Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight;color:pagePicker.services.uiOnSurfaceVariant
            }
        }
        CanvasRailButton{
            services:pagePicker.services
            objectName:"nextNotebookPage";glyph:pagePicker.services.glyphSet.chevronRight;label:qsTr("Next page")
            enabled:pagePicker.canJump&&pagePicker.index+1<pagePicker.pages.length;onClicked:pagePicker.step(1)
        }
    }
    RowLayout {
        visible:pagePicker.enteringPage
        Layout.fillWidth:true
        TextField{
            id:pageNumberInput
            objectName:"pageNumberInput"
            Layout.fillWidth:true
            implicitHeight:pagePicker.services.touchTarget
            placeholderText:qsTr("Page number (1–%1)").arg(pagePicker.pages.length)
            Accessible.name:placeholderText
            inputMethodHints:Qt.ImhDigitsOnly
            validator:IntValidator{bottom:1;top:Math.max(1,pagePicker.pages.length)}
            Keys.onEscapePressed:pagePicker.endJump()
            onAccepted:if(confirmPageJump.enabled)pagePicker.jumpTo(Number(text)-1)
        }
        Button{
            id:confirmPageJump
            objectName:"confirmPageJump"
            text:qsTr("Go")
            highlighted:true
            implicitHeight:pagePicker.services.touchTarget
            enabled:pagePicker.canJump&&pageNumberInput.acceptableInput&&
                Number(pageNumberInput.text)>=1&&Number(pageNumberInput.text)<=pagePicker.pages.length
            onClicked:pagePicker.jumpTo(Number(pageNumberInput.text)-1)
        }
        CanvasRailButton{
            services:pagePicker.services
            glyph:pagePicker.services.glyphSet.close
            label:qsTr("Cancel page jump")
            onClicked:pagePicker.endJump()
        }
    }
    Button{
        objectName:"returnFromPageJump"
        visible:!pagePicker.enteringPage&&pagePicker.returnPageIndex>=0&&pagePicker.returnPageIndex!==pagePicker.index
        text:qsTr("Back to page %1").arg(pagePicker.returnPageIndex+1)
        Layout.fillWidth:true
        implicitHeight:pagePicker.services.touchTarget
        enabled:pagePicker.canJump
        onClicked:pagePicker.returnFromJump()
    }
    RowLayout {
        visible:pagePicker.boundedPage&&!pagePicker.enteringPage
        enabled:!pagePicker.editor.diagnosticRecording&&!pagePicker.editor.fileImportBusy&&!pagePicker.editor.pageExportBusy
        Layout.fillWidth:true
        Button {
            objectName:"fitNotebookPage"
            text:qsTr("Fit page")
            Accessible.description:qsTr("Show the whole page upright.")
            Layout.fillWidth:true
            implicitHeight:pagePicker.services.touchTarget
            onClicked:pagePicker.fit(false)
        }
        Button {
            objectName:"fitNotebookWidth"
            text:qsTr("Fit width")
            Accessible.description:qsTr("Show the page upright at reading width.")
            Layout.fillWidth:true
            implicitHeight:pagePicker.services.touchTarget
            onClicked:pagePicker.fit(true)
        }
    }
    RowLayout {
        Layout.fillWidth:true
        Button{objectName:"renamePageButton";text:qsTr("Rename");Layout.fillWidth:true;implicitHeight:pagePicker.services.touchTarget;enabled:pagePicker.canManage;onClicked:pagePicker.renameDialog.open()}
        Button{objectName:"editNotebookPageButton";text:qsTr("Size");Layout.fillWidth:true;Accessible.name:qsTr("Page size");implicitHeight:pagePicker.services.touchTarget;enabled:pagePicker.canManage;onClicked:pagePicker.sizePanel.begin(false)}
        Button {
            objectName:"duplicateNotebookPage";text:qsTr("Duplicate");Layout.fillWidth:true;implicitHeight:pagePicker.services.touchTarget
            enabled:pagePicker.canManage
            Accessible.description:qsTr("Duplicate the current page.")
            onClicked:if(pagePicker.editor.duplicateNotebookPage(pagePicker.editor.notebookPages.active)){
                pagePicker.onlyBookmarks=false
                pagePicker.revealActivePage()
            }
        }
    }
}
