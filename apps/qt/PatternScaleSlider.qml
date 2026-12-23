import QtQuick
import QtQuick.Controls
import "PageStyle.js" as PageStyle

// Distance of the lines on the open page. The page follows while it moves, but
// each step is written to the notebook, so it takes at most one per frame or two.
CanvasStylusSlider {
    id:scale
    required property var services
    readonly property var style:scale.services.paperStyle
    readonly property real distance:style.pattern===1?style.y:style.x
    property real wanted:-1
    function want(fraction) { wanted=PageStyle.scaleSpacing(fraction);if(!pace.running)pace.start() }
    function apply() {
        if(wanted<0)return
        const next=wanted
        wanted=-1
        scale.services.applyPaperStyle(PageStyle.scaled(scale.style,next),false)
    }
    from:0;to:1
    onMoved:want(value)
    onPressedChanged:if(!pressed)apply()
    onPenMoved:fraction=>want(fraction)
    onPenFinished:apply()
    Binding{target:scale;property:"value";value:PageStyle.scaleFraction(scale.distance);when:!scale.pressed;restoreMode:Binding.RestoreNone}
    Timer{id:pace;interval:60;onTriggered:scale.apply()}
    Accessible.name:qsTr("Pattern scale, %1").arg(PageStyle.millimetres(distance))
}
