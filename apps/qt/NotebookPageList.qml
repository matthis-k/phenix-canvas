import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The pages of a notebook, to open and to rearrange.
CanvasListView {
    id:pageList
    required property var services
    required property var editor
    required property var pages
    property bool presenting:false
    signal pagePicked()
    model:pageList.pages.visiblePages
    // Preview insertion by translating stable delegates. The model and
    // pointer grab survive until the single persisted move on release.
    property int dragSource:-1
    property int dragTarget:-1
    property real dragPointerY:0
    property real dragOffset:0
    property real dragOriginY:0
    property real dragPitch:1
    property string dragId:""
    property var dragOwner:null
    readonly property bool reordering:dragSource>=0
    function beginReorder(row,pointerY,owner){
        if(reordering||!presenting||!pageList.pages.canManage||pageList.pages.onlyBookmarks)return false
        dragOwner=owner
        dragSource=row.index;dragTarget=row.index;dragId=row.modelData.id
        dragPointerY=pointerY;dragOriginY=row.y
        dragOffset=pointerY+contentY-row.y
        dragPitch=row.height+spacing
        return true
    }
    function updateReorder(pointerY){
        if(!reordering)return
        dragPointerY=pointerY
        const relative=(pointerY+contentY-dragOffset-dragOriginY)/dragPitch
        const next=Math.max(0,Math.min(count-1,dragSource+Math.round(relative)))
        // A small spatial hysteresis prevents repeated swaps at a boundary.
        if(next!==dragTarget&&Math.abs(relative-(dragTarget-dragSource))>.58)
            dragTarget=next
    }
    function endReorder(commit){
        const source=dragId, target=dragTarget, changed=target!==dragSource
        dragSource=-1;dragTarget=-1;dragId="";dragOwner=null
        if(commit&&changed)pageList.pages.reorder(source,target)
    }
    interactive:!reordering
    // Keep the grabbed delegate alive during edge scrolling, even if its original slot leaves the viewport.
    cacheBuffer:reordering?Math.max(height,Math.abs(contentY-dragOriginY)+height):height
    onPresentingChanged:if(!presenting&&reordering)endReorder(false)
    // Model replacements (bookmark filter, notebook change) cannot
    // carry a pointer preview across to an unrelated page at that index.
    onModelChanged:if(reordering)endReorder(false)
    Timer {
        interval:16;repeat:true;running:pageList.reordering
        onTriggered:{
            const y=pageList.dragPointerY,h=pageList.height
            const delta=y<48?-Math.min(14,(48-y)*.25):y>h-48?Math.min(14,(y-h+48)*.25):0
            if(delta){
                const start=pageList.originY
                pageList.contentY=Math.max(start,Math.min(start+Math.max(0,pageList.contentHeight-h),pageList.contentY+delta))
                pageList.updateReorder(y)
            }
        }
    }
    currentIndex:pageList.pages.visiblePages.findIndex(page=>page.id===pageList.editor.notebookPages.active)
    clip:true

    delegate:ItemDelegate {
        id:pageRow
        required property var modelData
        required property int index
        readonly property int pageNumber:(pageList.pages.onlyBookmarks ?
            pageList.pages.pages.findIndex(p=>p.id===modelData.id) : index)+1
        objectName:"notebookPage-"+modelData.id
        width:ListView.view.width
        height:Math.max(pageList.services.touchTarget,implicitHeight)
        highlighted:modelData.id===pageList.editor.notebookPages.active
        Accessible.name:qsTr("Page %1").arg(pageNumber)+(modelData.title?", "+modelData.title:"")+", "+pageList.pages.sheetLabel(modelData)
        Accessible.description:modelData.bookmarked?qsTr("Bookmarked"):""
        Accessible.checkable:true
        Accessible.checked:highlighted
        implicitHeight:88
        readonly property bool lifted:pageList.reordering&&pageList.dragSource===index
        readonly property real previewShift:!pageList.reordering?0:lifted?
            pageList.dragPointerY+pageList.contentY-pageList.dragOffset-y:
            (pageList.dragSource<index&&index<=pageList.dragTarget?-pageList.dragPitch:
             pageList.dragTarget<=index&&index<pageList.dragSource?pageList.dragPitch:0)
        z:lifted?10:0
        transform:Translate {
            y:pageRow.previewShift
            Behavior on y {enabled:pageList.reordering&&!pageRow.lifted;NumberAnimation{duration:100;easing.type:Easing.OutCubic}}
        }
        Rectangle {
            anchors.fill:parent;anchors.margins:3
            z:1;radius:8;color:"transparent";border.width:2;border.color:pageList.services.uiFocus
            visible:pageRow.lifted
        }
        contentItem:RowLayout {
            spacing:12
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
                Canvas {
                    visible:inkThumbnail.status!==Image.Ready
                    id:paperIcon
                    anchors.centerIn:parent
                    readonly property bool finite:modelData.width_mm>0
                    readonly property real ar:finite?modelData.width_mm/modelData.height_mm:1.28
                    width:Math.min(56,48*ar);height:Math.min(48,56/ar)
                    property int pattern:modelData.pattern||0
                    onPatternChanged:requestPaint()
                    onPaint:{
                        const c=getContext("2d")
                        c.clearRect(0,0,width,height)
                        c.fillStyle=pageList.services.uiSurface
                        c.fillRect(1,1,width-2,height-2)
                        c.strokeStyle=pageList.services.uiOutline
                        c.fillStyle=pageList.services.uiIndicator
                        c.save()
                        c.beginPath();c.rect(4,4,width-8,height-8);c.clip()
                        if(pattern===4){
                            for(let y=7;y<height;y+=7)for(let x=7;x<width;x+=7)c.fillRect(x,y,1,1)
                        }else if(pattern===3){
                            c.beginPath()
                            for(let y=6;y<height+6;y+=6)for(let x=3;x<width+6;x+=12){
                                const dx=(Math.floor(y/6)%2)*6
                                c.moveTo(x+dx,y);c.lineTo(x+dx+3,y-3);c.lineTo(x+dx+8,y-3);c.lineTo(x+dx+11,y)
                            }
                            c.stroke()
                        }else if(pattern>0){
                            c.beginPath()
                            for(let y=7;y<height;y+=7){c.moveTo(4,y);c.lineTo(width-4,y)}
                            if(pattern===2)for(let x=7;x<width;x+=7){c.moveTo(x,4);c.lineTo(x,height-4)}
                            c.stroke()
                        }
                        c.restore()
                        c.strokeStyle=pageList.services.uiIndicator
                        if(!finite)c.setLineDash([3,3])
                        c.strokeRect(1,1,width-2,height-2)
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth:true
                spacing:3
                Label {
                    Layout.fillWidth:true
                    text:modelData.title||qsTr("Page %1").arg(pageRow.pageNumber)
                    elide:Text.ElideRight
                    font.weight:Font.DemiBold
                    color:pageList.services.uiOnSurface
                }
                Label {
                    Layout.fillWidth:true;elide:Text.ElideRight
                    text:pageList.pages.sheetLabel(modelData)+" · "+
                        ["Plain","Ruled","Grid","Hex","Dots"][modelData.pattern||0]
                    font.pixelSize:12;color:pageList.services.uiOnSurfaceVariant
                }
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
                services:pageList.services
                id:pageGrip
                objectName:"notebookPageGrip-"+pageRow.modelData.id
                glyph:"M 7 8 H 17 M 7 12 H 17 M 7 16 H 17"
                visible:!pageList.pages.onlyBookmarks&&pageList.pages.pages.length>1&&pageList.pages.canManage
                label:qsTr("Reorder page %1").arg(pageRow.index+1)
                Accessible.description:qsTr("Drag to reorder, or press Up and Down.")
                focusPolicy:Qt.StrongFocus
                Keys.onUpPressed:if(!pageList.reordering)pageList.pages.reorder(pageRow.modelData.id,pageRow.index-1)
                Keys.onDownPressed:if(!pageList.reordering)pageList.pages.reorder(pageRow.modelData.id,pageRow.index+1)
                HoverHandler{cursorShape:pageDrag.active?Qt.ClosedHandCursor:Qt.OpenHandCursor}
                DragHandler {
                    id:pageDrag
                    target:null
                    xAxis.enabled:false
                    grabPermissions:PointerHandler.CanTakeOverFromItems|PointerHandler.CanTakeOverFromHandlersOfDifferentType
                    onCentroidChanged:if(active&&pageList.dragOwner===pageDrag){
                        const p=pageList.mapFromItem(null,centroid.scenePosition.x,centroid.scenePosition.y)
                        pageList.updateReorder(p.y)
                    }
                    onGrabChanged:transition=>{
                        if(transition===PointerDevice.GrabExclusive){
                            const p=pageList.mapFromItem(null,centroid.scenePosition.x,centroid.scenePosition.y)
                            const press=pageList.mapFromItem(null,centroid.scenePressPosition.x,centroid.scenePressPosition.y)
                            if(pageList.beginReorder(pageRow,press.y,pageDrag))
                                pageList.updateReorder(p.y)
                        }else if(pageList.dragOwner===pageDrag){
                            if(transition===PointerDevice.CancelGrabExclusive)pageList.endReorder(false)
                            else if(transition===PointerDevice.UngrabExclusive)pageList.endReorder(true)
                        }
                    }
                }
            }
        }
        enabled:!pageList.editor.diagnosticRecording || highlighted
        onClicked:if(pageList.editor.selectNotebookPage(modelData.id))pageList.pagePicked()
    }
}
