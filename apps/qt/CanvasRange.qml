import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import "SettingsSpacing.js" as SettingGap

// Two boundaries on one track, such as the thinnest and thickest stroke. Qt
// handles mouse, touch and keyboard; the pen needs its own handlers.
RangeSlider {
    id:rangeControl
    required property var services
    required property var descriptor
    required property var pair
    signal edited(var next)
    signal finished()
    readonly property bool usable:descriptor.kind.type==="range"
    background:CanvasSemanticTrack {
        services:rangeControl.services
        readonly property real leading:rangeControl.first.handle ? rangeControl.first.handle.width/2 : 5
        readonly property real trailing:rangeControl.second.handle ? rangeControl.second.handle.width/2 : 5
        x:rangeControl.leftPadding+leading
        y:(rangeControl.height-height)/2
        width:Math.max(0,rangeControl.availableWidth-leading-trailing)
        height:36
        descriptor:rangeControl.descriptor
        lowerFraction:rangeControl.first.position
        fraction:rangeControl.second.position
        mirrored:rangeControl.mirrored
        focused:rangeControl.visualFocus
    }
    // Qt handles mouse, touch and keyboard. Tablet events
    // need a horizontal handler like the single-value slider.
    function penFraction(point) {
        const inset = first.handle ? first.handle.width/2 : 8
        const room = Math.max(1, availableWidth - 2*inset)
        const value = Math.max(0, Math.min(1, (point.x-leftPadding-inset)/room))
        return mirrored ? 1-value : value
    }
    function penEndpoint(press, next) {
        const nearFirst = Math.abs(press-first.position)
        const nearSecond = Math.abs(press-second.position)
        if (Math.abs(nearFirst-nearSecond) <= 0.000001)
            return next < (first.position+second.position)*0.5 ? 0 : 1
        return nearFirst < nearSecond ? 0 : 1
    }
    function samplePen(which, fraction) {
        const value = from+fraction*(to-from)
        const next = which===0
            ? [Math.min(value,second.value),second.value]
            : [first.value,Math.max(value,first.value)]
        edited(next)
    }
    DragHandler {
        target:null
        acceptedDevices:PointerDevice.Stylus|PointerDevice.Airbrush
        acceptedPointerTypes:PointerDevice.Pen|PointerDevice.Eraser
        xAxis.enabled:true
        yAxis.enabled:false
        property int endpoint:-1
        onActiveChanged:{
            if (active) {
                const now = rangeControl.penFraction(centroid.position)
                endpoint = rangeControl.penEndpoint(rangeControl.penFraction(centroid.pressPosition), now)
                rangeControl.samplePen(endpoint, now)
            } else if (endpoint>=0) {
                endpoint = -1
                rangeControl.finished()
            }
        }
        onCentroidChanged:if(active&&endpoint>=0)
            rangeControl.samplePen(endpoint,rangeControl.penFraction(centroid.position))
    }
    TapHandler {
        acceptedDevices:PointerDevice.Stylus|PointerDevice.Airbrush
        acceptedPointerTypes:PointerDevice.Pen|PointerDevice.Eraser
        onTapped:point=>{
            const next = rangeControl.penFraction(point.position)
            rangeControl.samplePen(rangeControl.penEndpoint(next,next),next)
            rangeControl.finished()
        }
    }
    component RangeHit: Item {
        required property real location
        width:16;height:36
        x:rangeControl.leftPadding+location*(rangeControl.availableWidth-width)
        y:(rangeControl.height-height)/2
    }
    first.handle:RangeHit {location:rangeControl.first.visualPosition}
    second.handle:RangeHit {location:rangeControl.second.visualPosition}
    from:Number(descriptor.kind.min ?? 0)
    to:Number(descriptor.kind.max ?? 1)
    first.value:usable?Number(pair?.[0] ?? from):from
    second.value:usable?Number(pair?.[1] ?? to):to
    live:true
    first.onMoved:edited([first.value,second.value])
    second.onMoved:edited([first.value,second.value])
    first.onPressedChanged:if(!first.pressed)rangeControl.finished()
    second.onPressedChanged:if(!second.pressed)rangeControl.finished()
    Accessible.name:descriptor.label
}
