import QtQuick

// A list whose rows can be dragged to another place. Rows are equally high and
// their model entries have an `id`; a CanvasReorderGrip in the row starts a drag.
CanvasListView {
    id:reorderList
    property bool canReorder:true
    signal reordered(string id,int target)
    // How far the row at `index`, laid out at `y`, moves to preview the drop.
    function previewShift(index,y) {
        if(!reordering)return 0
        if(index===dragSource)return dragPointerY+contentY-dragOffset-y
        return dragSource<index&&index<=dragTarget?-dragPitch:
            dragTarget<=index&&index<dragSource?dragPitch:0
    }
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
        if(reordering||!canReorder)return false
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
        if(commit&&changed)reordered(source,target)
    }
    interactive:!reordering
    // Keep the grabbed delegate alive during edge scrolling, even if its original slot leaves the viewport.
    cacheBuffer:reordering?Math.max(height,Math.abs(contentY-dragOriginY)+height):height
    onCanReorderChanged:if(!canReorder&&reordering)endReorder(false)
    // Model replacements (a filter, another notebook) cannot
    // carry a pointer preview across to an unrelated row at that index.
    onModelChanged:if(reordering)endReorder(false)
    Timer {
        interval:16;repeat:true;running:reorderList.reordering
        onTriggered:{
            const y=reorderList.dragPointerY,h=reorderList.height
            const delta=y<48?-Math.min(14,(48-y)*.25):y>h-48?Math.min(14,(y-h+48)*.25):0
            if(delta){
                const start=reorderList.originY
                reorderList.contentY=Math.max(start,Math.min(start+Math.max(0,reorderList.contentHeight-h),reorderList.contentY+delta))
                reorderList.updateReorder(y)
            }
        }
    }
}
