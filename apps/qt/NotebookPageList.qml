import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "PageStyle.js" as PageStyle

// The pages of a notebook, to open and to rearrange.
CanvasReorderList {
    id:pageList
    required property var services
    required property var editor
    required property var pages
    property bool presenting:false
    signal pagePicked(string id)
    signal menuRequested(string id,Item anchor)
    // Held where there is no page.
    signal emptyHeld(real x,real y)
    model:pageList.pages.visiblePages
    canReorder:presenting&&pageList.pages.canManage&&!pageList.pages.onlyBookmarks&&!pageList.pages.query.trim()
    onReordered:(id,target)=>pageList.pages.reorder(id,target)
    currentIndex:pageList.pages.visiblePages.findIndex(page=>page.id===pageList.editor.notebookPages.active)
    clip:true
    TapHandler {
        parent:pageList
        onLongPressed:{
            const p=point.position
            if(pageList.indexAt(p.x+pageList.contentX,p.y+pageList.contentY)<0)pageList.emptyHeld(p.x,p.y)
        }
    }

    delegate:ItemDelegate {
        id:pageRow
        required property var modelData
        required property int index
        readonly property int pageNumber:pageList.pages.pages.findIndex(p=>p.id===modelData.id)+1
        readonly property bool picked:pageList.pages.selecting&&pageList.pages.selected.includes(modelData.id)
        objectName:"notebookPage-"+modelData.id
        width:ListView.view.width
        height:Math.max(pageList.services.touchTarget,implicitHeight)
        highlighted:modelData.id===pageList.editor.notebookPages.active
        Accessible.name:qsTr("Page %1").arg(pageNumber)+(modelData.title?", "+modelData.title:"")+", "+PageStyle.sheetLabel(modelData)
        Accessible.description:[modelData.bookmarked?qsTr("Bookmarked"):"",modelData.hidden?qsTr("Hidden"):""].filter(x=>x).join(", ")
        Accessible.checkable:true
        Accessible.checked:pageList.pages.selecting?picked:highlighted
        leftPadding:0;rightPadding:0
        implicitHeight:88
        readonly property bool lifted:pageList.reordering&&pageList.dragSource===index
        z:lifted?10:0
        transform:Translate {
            y:pageList.previewShift(pageRow.index,pageRow.y)
            Behavior on y {enabled:pageList.reordering&&!pageRow.lifted;NumberAnimation{duration:100;easing.type:Easing.OutCubic}}
        }
        Rectangle {
            anchors.fill:parent;anchors.margins:3
            z:1;radius:8;color:"transparent";border.width:2;border.color:pageList.services.uiFocus
            visible:pageRow.lifted
        }
        contentItem:RowLayout {
            spacing:8
            opacity:pageRow.modelData.hidden?.55:1
            // One place for both: a tap selects the page, a drag moves it.
            CanvasReorderGrip {
                id:pageGrip
                services:pageList.services
                list:pageList;row:pageRow
                objectName:"notebookPageGrip-"+pageRow.modelData.id
                Layout.preferredWidth:40
                enabled:pageList.pages.canManage
                checked:pageRow.picked
                label:pageList.pages.selecting?qsTr("Select page %1").arg(pageRow.pageNumber):qsTr("Move page %1").arg(pageRow.pageNumber)
                Accessible.description:qsTr("Tap to select. Drag to move, or press Up and Down.")
                background:null
                Binding{target:pageGrip;property:"glyph";when:pageList.pages.selecting
                    value:pageRow.picked?pageList.services.glyphSet.select:pageList.services.glyphSet.unselected}
                onClicked:pageList.pages.select(pageRow.modelData.id,!pageRow.picked)
            }
            Item {
                Layout.preferredWidth:62
                Layout.preferredHeight:65
                Image{
                    id:inkThumbnail
                    objectName:"notebookThumbnail-"+modelData.id
                    anchors.fill:parent
                    fillMode:Image.PreserveAspectFit
                    cache:false
                    source:pageList.presenting?pageList.editor.pagePreview(modelData.id):""
                    Accessible.ignored:true
                    Connections {
                        target:pageList.editor
                        function onDevicePaperChanged(){
                            if(pageList.presenting)inkThumbnail.source=pageList.editor.pagePreview(modelData.id)
                        }
                        function onPagePreviewReady(id,image){
                            if(id===modelData.id&&pageList.presenting)inkThumbnail.source=image
                        }
                        function onNotebookPageSaved(id){
                            if(id===modelData.id&&pageList.presenting)pageList.editor.pagePreview(id)
                        }
                    }
                    Connections {
                        target:pageList
                        function onPresentingChanged(){
                            inkThumbnail.source=pageList.presenting?pageList.editor.pagePreview(modelData.id):""
                        }
                    }
                }
                PaperSwatch {
                    visible:inkThumbnail.status!==Image.Ready
                    anchors.centerIn:parent
                    readonly property real ratio:PageStyle.bounded(pageRow.modelData)?pageRow.modelData.width_mm/pageRow.modelData.height_mm:1.28
                    width:Math.min(56,48*ratio);height:Math.min(48,56/ratio)
                    paper:pageList.services.uiSurface;mark:pageList.services.uiOutline;frame:pageList.services.uiIndicator
                    pattern:pageRow.modelData.pattern||0;pitch:7
                    open:!PageStyle.bounded(pageRow.modelData)
                }
            }
            ColumnLayout {
                Layout.fillWidth:true
                spacing:3
                Label {
                    Layout.fillWidth:true
                    text:modelData.title?pageRow.pageNumber+" · "+modelData.title:qsTr("Page %1").arg(pageRow.pageNumber)
                    elide:Text.ElideRight
                    font.weight:Font.DemiBold
                    color:pageList.services.uiOnSurface
                }
                Label {
                    Layout.fillWidth:true;elide:Text.ElideRight
                    text:PageStyle.sheetLabel(modelData)+" · "+PageStyle.patterns[modelData.pattern||0]
                    font.pixelSize:12;color:pageList.services.uiOnSurfaceVariant
                }
            }
            CanvasToolIcon {
                theme:pageList.services
                visible:!!pageRow.modelData.hidden
                svg:pageList.services.glyphSet.hidden;ink:pageList.services.uiOnSurfaceVariant
                width:18;height:18
                Layout.preferredWidth:18;Layout.preferredHeight:18
                Accessible.ignored:true
            }
            CanvasToolIcon{
                theme:pageList.services
                visible:!!pageRow.modelData.bookmarked
                svg:pageList.services.glyphSet.bookmark;ink:pageList.services.uiIndicator
                width:16;height:16
                Layout.preferredWidth:16;Layout.preferredHeight:16
                Accessible.ignored:true
            }
            CanvasRailButton {
                id:pageMenu
                services:pageList.services
                objectName:"notebookPageMenu-"+pageRow.modelData.id
                visible:!pageList.pages.selecting
                glyph:pageList.services.glyphSet.more
                label:qsTr("Options for page %1").arg(pageRow.pageNumber)
                onClicked:pageList.menuRequested(pageRow.modelData.id,pageMenu)
            }
        }
        enabled:!pageList.editor.diagnosticRecording || highlighted
        onClicked:{
            if(pageList.pages.selecting)pageList.pages.select(modelData.id,!picked)
            else pageList.pagePicked(modelData.id)
        }
        // Holding lifts the page: move it to another place, or let go to select it.
        property bool held:false
        function settle(commit) {
            if(!held)return
            held=false
            if(pageList.dragOwner!==pageRow)return
            const stayed=pageList.dragTarget===pageList.dragSource
            pageList.endReorder(commit)
            if(commit&&stayed)pageList.pages.select(modelData.id,true)
        }
        onPressAndHold:{
            const y=pageRow.mapToItem(pageList,pressX,pressY).y
            if(pageList.beginReorder(pageRow,y,pageRow))held=true
            else if(pageList.pages.canManage)pageList.pages.select(modelData.id,true)
        }
        PointHandler {
            onPointChanged:if(pageRow.held&&active)
                pageList.updateReorder(pageList.mapFromItem(null,point.scenePosition.x,point.scenePosition.y).y)
            onCanceled:pageRow.settle(false)
            onActiveChanged:if(!active)pageRow.settle(true)
        }
    }
}
