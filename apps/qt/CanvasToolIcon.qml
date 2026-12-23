import QtQuick
import QtQuick.Shapes

Shape {
    required property var theme
    id: glyphShape
    property string svg: ""
    property color ink: theme.uiOnSurface
    property string colorSample: ""
    property string sampleColorHex: ""
    readonly property bool colorSampleVisible:colorSample.length>0&&sampleColorHex.length>0
    readonly property color sampleInk:colorSampleVisible?sampleColorHex:"transparent"
    implicitWidth: 24; implicitHeight: 24
    width:24; height:24
    // CurveRenderer provides analytic antialiasing on the GPU, with
    // the native QPainter fallback on the software scenegraph.
    // No low-DPI texture or full-window multisampling is needed.
    preferredRendererType:Shape.CurveRenderer
    antialiasing:true
    // A 24-unit optical grid for every glyph, not only colored
    // brushes. Keep square geometry centered in non-square slots.
    readonly property real glyphExtent:Math.min(width,height)
    transform:[
        Scale{xScale:glyphShape.glyphExtent/24;yScale:xScale},
        Translate{x:(glyphShape.width-glyphShape.glyphExtent)/2;y:(glyphShape.height-glyphShape.glyphExtent)/2}
    ]
    ShapePath {
        // Exactly the chosen color, whatever the backdrop. Only the fill color
        // may change here: the curve renderer of Qt 6.10 keeps the previous color
        // when a path's stroke changes in the same frame.
        strokeWidth:0
        strokeColor:"transparent"
        fillColor:glyphShape.sampleInk
        PathSvg{path:glyphShape.colorSample}
    }
    ShapePath {
        strokeColor:glyphShape.ink
        strokeWidth:2
        fillColor:"transparent"
        capStyle:ShapePath.RoundCap
        joinStyle:ShapePath.RoundJoin
        PathSvg{path:glyphShape.svg}
    }
}
