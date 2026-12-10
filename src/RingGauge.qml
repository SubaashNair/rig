import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Shapes

// A ring that fills clockwise from the top as the reading rises, with the
// reading in the middle.
Item {
    id: gauge

    // How full the ring is, from 0 to 1.
    property real fraction: 0
    property color color: theme.accent
    property color track: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.10)
    property color disc: "transparent"
    property color muted: theme.foreground
    property string value
    property string unit
    property real thickness: Math.max(6, width / 14)

    property real shown: Math.max(0, Math.min(1, fraction))
    Behavior on shown { NumberAnimation { duration: 400; easing.type: Easing.OutCubic } }

    implicitWidth: 140
    implicitHeight: 140

    // A disc behind the numbers keeps them readable over what's behind.
    Rectangle {
        anchors.centerIn: parent
        width: parent.width - gauge.thickness
        height: width
        radius: width / 2
        color: gauge.disc
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: "transparent"
            strokeColor: gauge.track
            strokeWidth: gauge.thickness
            capStyle: ShapePath.FlatCap
            PathAngleArc {
                centerX: gauge.width / 2
                centerY: gauge.height / 2
                radiusX: (gauge.width - gauge.thickness) / 2
                radiusY: radiusX
                startAngle: 0
                sweepAngle: 360
            }
        }
        ShapePath {
            fillColor: "transparent"
            strokeColor: gauge.color
            strokeWidth: gauge.thickness
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: gauge.width / 2
                centerY: gauge.height / 2
                radiusX: (gauge.width - gauge.thickness) / 2
                radiusY: radiusX
                // From twelve o'clock; clockwise in every language, as a
                // clock's hands are.
                startAngle: -90
                sweepAngle: 360 * Math.max(0.001, gauge.shown)
            }
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: -2
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: gauge.value
            color: gauge.color
            font.pixelSize: Math.round(gauge.width / 4.6)
            font.bold: true
            font.features: { "tnum": 1 }
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: gauge.unit
            color: gauge.muted
            font.pixelSize: Math.max(11, Math.round(gauge.width / 12))
        }
    }
}
