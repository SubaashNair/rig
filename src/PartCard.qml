import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A card for one part of the machine, the same on every tab: the part's
// color along the top, a badge naming it, a title and a line under it, an
// optional pill on the far side, and whatever the tab puts below.
Rectangle {
    id: card

    // cpu, mem, gpu, disk, net, battery, hwmon, system or os.
    property string kind
    property string title
    property string subtitle
    property bool subtitleLarge: false
    property string pillText
    property color pillColor: tint
    property color panel
    property color muted
    // Graphs fill a card of a set height; the other tabs size it to fit.
    property bool stretch: false
    default property alias content: body.data

    readonly property color tint: colorOf(kind)
    // The line under the title leads only when there is one; otherwise the
    // title does.
    readonly property bool leads: subtitleLarge && subtitle !== ""

    // Each part in its own color, so a card is found at a glance.
    function colorOf(kind) {
        switch (kind) {
        case "cpu": return theme.accent
        case "mem": return theme.colors.magenta || theme.accent
        case "gpu": return theme.colors.green || theme.accent
        case "disk": return theme.colors.yellow || theme.accent
        case "net": return theme.colors.cyan || theme.accent
        case "system": return theme.colors.blue || theme.accent
        case "os": return theme.colors.cyan || theme.accent
        default: return theme.colors.orange || theme.colors.red || theme.accent
        }
    }

    // Short technical names, the same in every language.
    function badgeOf(kind) {
        switch (kind) {
        case "cpu": return "CPU"
        case "mem": return "RAM"
        case "gpu": return "GPU"
        case "disk": return "I/O"
        case "net": return "NET"
        case "battery": return "BAT"
        case "system": return "SYS"
        case "os": return "OS"
        default: return "°C"
        }
    }

    function faint(color, alpha) {
        return Qt.rgba(color.r, color.g, color.b, alpha)
    }

    implicitHeight: layout.implicitHeight + 34
    radius: theme.radius
    color: panel
    clip: true

    // The part's color as a thin edge along the top.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 3
        color: card.tint
        opacity: 0.85
    }

    ColumnLayout {
        id: layout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: card.stretch ? parent.bottom : undefined
        anchors.margins: 16
        anchors.topMargin: 18
        spacing: 14

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 40
                Layout.preferredHeight: 40
                Layout.alignment: Qt.AlignTop
                radius: Math.min(8, theme.radius)
                color: card.faint(card.tint, 0.16)
                Label {
                    anchors.centerIn: parent
                    text: card.badgeOf(card.kind)
                    color: card.tint
                    font.bold: true
                    font.pixelSize: 12
                    font.letterSpacing: 0.5
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: card.leads ? 2 : 0
                Label {
                    Layout.fillWidth: true
                    text: card.title
                    horizontalAlignment: Text.AlignLeft
                    color: card.leads ? card.muted : theme.foreground
                    font.bold: !card.leads
                    font.pixelSize: card.leads ? 12 : 16
                    elide: Text.ElideRight
                }
                Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: card.subtitle
                    horizontalAlignment: Text.AlignLeft
                    color: card.leads ? theme.foreground : card.muted
                    font.bold: card.leads
                    font.pixelSize: card.leads ? 16 : 12
                    wrapMode: card.leads ? Text.Wrap : Text.NoWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                visible: card.pillText !== ""
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: 6
                Layout.preferredHeight: 28
                Layout.preferredWidth: pill.implicitWidth + 24
                radius: 14
                color: card.faint(card.pillColor, 0.14)
                border.color: card.faint(card.pillColor, 0.35)
                Label {
                    id: pill
                    anchors.centerIn: parent
                    text: card.pillText
                    color: card.pillColor
                    font.bold: true
                    font.features: { "tnum": 1 }
                }
            }
        }

        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: card.stretch
            spacing: 10
        }
    }
}
