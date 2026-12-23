import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

// A rounded Rectangle has too few edge pieces for a circle this large.
Shape {
    id: ring
    property color ink
    property real thickness: 1
    height: width
    preferredRendererType: Shape.CurveRenderer
    ShapePath {
        strokeColor: ring.ink
        strokeWidth: ring.thickness
        fillColor: "transparent"
        PathAngleArc {
            centerX: ring.width/2; centerY: ring.width/2
            radiusX: Math.max(0,(ring.width-ring.thickness)/2); radiusY: radiusX
            sweepAngle: 360
        }
    }
}
