import QtQuick

// Drag it to move its row in a CanvasReorderList; Up and Down work as well.
CanvasRailButton {
    id:grip
    required property CanvasReorderList list
    required property Item row
    glyph:"M 9 6 H 9.5 M 15 6 H 15.5 M 9 12 H 9.5 M 15 12 H 15.5 M 9 18 H 9.5 M 15 18 H 15.5"
    Accessible.description:qsTr("Drag to reorder, or press Up and Down.")
    focusPolicy:Qt.StrongFocus
    Keys.onUpPressed:if(!grip.list.reordering&&grip.row.index>0)grip.list.reordered(grip.row.modelData.id,grip.row.index-1)
    Keys.onDownPressed:if(!grip.list.reordering&&grip.row.index+1<grip.list.count)grip.list.reordered(grip.row.modelData.id,grip.row.index+1)
    HoverHandler{cursorShape:drag.active?Qt.ClosedHandCursor:Qt.OpenHandCursor}
    DragHandler {
        id:drag
        target:null
        xAxis.enabled:false
        grabPermissions:PointerHandler.CanTakeOverFromItems|PointerHandler.CanTakeOverFromHandlersOfDifferentType
        onCentroidChanged:if(active&&grip.list.dragOwner===drag){
            const p=grip.list.mapFromItem(null,centroid.scenePosition.x,centroid.scenePosition.y)
            grip.list.updateReorder(p.y)
        }
        onGrabChanged:transition=>{
            if(transition===PointerDevice.GrabExclusive){
                const p=grip.list.mapFromItem(null,centroid.scenePosition.x,centroid.scenePosition.y)
                const press=grip.list.mapFromItem(null,centroid.scenePressPosition.x,centroid.scenePressPosition.y)
                if(grip.list.beginReorder(grip.row,press.y,drag))
                    grip.list.updateReorder(p.y)
            }else if(grip.list.dragOwner===drag){
                if(transition===PointerDevice.CancelGrabExclusive)grip.list.endReorder(false)
                else if(transition===PointerDevice.UngrabExclusive)grip.list.endReorder(true)
            }
        }
    }
}
