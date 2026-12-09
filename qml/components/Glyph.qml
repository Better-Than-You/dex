import QtQuick
import QtQuick.Shapes

/// Small stroked icons drawn as vectors, so the pill does not depend on an
/// icon font being installed. Shapes: check, close, copy, alert, play.
Item {
    id: root

    property string shape: "check"
    property color color: "white"
    property real stroke: 2.0
    property real progress: 1.0 // 0..1, draws the check mark in

    implicitWidth: 18
    implicitHeight: 18

    readonly property real s: Math.min(width, height) / 24

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: root.stroke
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: {
                    const s = root.s
                    const p = (x, y) => (x * s).toFixed(2) + " " + (y * s).toFixed(2)
                    switch (root.shape) {
                    case "check": {
                        // Two legs; `progress` draws them in order.
                        const k = Math.max(0, Math.min(1, root.progress))
                        const a = Math.min(1, k / 0.4)
                        const b = Math.max(0, (k - 0.4) / 0.6)
                        let d = "M " + p(5, 12.5) + " L " + p(5 + 4.5 * a, 12.5 + 4.5 * a)
                        if (b > 0)
                            d += " L " + p(9.5 + 9.5 * b, 17 - 10 * b)
                        return d
                    }
                    case "close":
                        return "M " + p(6.5, 6.5) + " L " + p(17.5, 17.5)
                             + " M " + p(17.5, 6.5) + " L " + p(6.5, 17.5)
                    case "copy":
                        return "M " + p(9, 9) + " L " + p(19, 9) + " L " + p(19, 19) + " L " + p(9, 19) + " Z"
                             + " M " + p(15, 9) + " L " + p(15, 5) + " L " + p(5, 5) + " L " + p(5, 15) + " L " + p(9, 15)
                    case "alert":
                        return "M " + p(12, 6.5) + " L " + p(12, 13.5) + " M " + p(12, 17.5) + " L " + p(12, 17.6)
                    case "play":
                        return "M " + p(9, 6.5) + " L " + p(17.5, 12) + " L " + p(9, 17.5) + " Z"
                    default:
                        return ""
                    }
                }
            }
        }
    }
}
