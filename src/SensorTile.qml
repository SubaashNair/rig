import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One reading: its name, the value now in large type, a meter, and below it
// the lowest, average and highest. Dense tiles leave the three to a tooltip.
Rectangle {
    id: tile

    required property string label
    required property string unit
    required property int decimals
    required property bool hasValue
    required property real current
    required property real minimum
    required property real maximum
    required property real average
    required property string text
    required property int level

    property bool dense: false
    property color tint: theme.accent
    property color muted: theme.foreground
    property var format
    property var levelColor

    readonly property bool degrees: unit === "°C"
    readonly property color valueColor: level > 0 ? levelColor(level) : theme.foreground
    // How full the meter is: percentages as they are, temperatures from 20 to
    // 100 °C, and anything else against the highest it has reached.
    readonly property real fill: !hasValue ? 0
        : unit === "%" ? current / 100
        : degrees ? (current - 20) / 80
        : maximum > 0 ? current / maximum : 0

    // The number and the unit apart, so the number can be set large; the
    // unit is the one formatting chose (KB/s or MB/s).
    function parts(value) {
        const shown = format(value, decimals, unit, translator.language)
        const space = shown.lastIndexOf(" ")
        return space < 0 ? [shown, ""] : [shown.slice(0, space), shown.slice(space + 1)]
    }
    // A statistic without its unit when it has the current value's.
    function brief(value) {
        const p = parts(value)
        return p[1] === parts(current)[1] ? p[0] : p[0] + " " + p[1]
    }
    // Lowest, average and highest share one unit, the one the highest is
    // shown in, so a rate that went from KB/s to MB/s reads as numbers alone
    // and the unit is said once, after them, when it isn't the current one.
    readonly property string statsUnit: hasValue ? parts(Math.max(Math.abs(minimum), Math.abs(maximum)))[1] : ""
    readonly property bool statsUnitShown: hasValue && statsUnit !== parts(current)[1]
    function statNumber(value, language) {
        if (unit === "MB/s" && statsUnit === "KB/s") {
            const kilobytes = value * 1000
            return kilobytes.toLocaleString(Qt.locale(), 'f', Math.abs(kilobytes) < 9.95 ? 1 : 0)
        }
        if (unit === "MB/s")
            return value.toLocaleString(Qt.locale(), 'f', decimals)
        return parts(value)[0]
    }

    implicitHeight: content.implicitHeight + (dense ? 20 : 24)
    radius: Math.min(4, theme.radius)
    color: hover.hovered ? Qt.rgba(tint.r, tint.g, tint.b, 0.10)
                         : Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.55)
    border.color: hover.hovered ? Qt.rgba(tint.r, tint.g, tint.b, 0.35) : "transparent"
    Behavior on color { ColorAnimation { duration: 120 } }

    HoverHandler { id: hover }

    ToolTip.visible: dense && hover.hovered && hasValue
    ToolTip.delay: 400
    ToolTip.text: qsTr("Lowest %1 · Average %2 · Highest %3").arg(brief(minimum)).arg(brief(average)).arg(brief(maximum))

    ColumnLayout {
        id: content
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: tile.dense ? 4 : 6

        Label {
            Layout.fillWidth: true
            text: tile.label
            horizontalAlignment: Text.AlignLeft
            color: tile.muted
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        // The value now.
        RowLayout {
            Layout.fillWidth: true
            visible: tile.hasValue
            spacing: 4
            Label {
                id: number
                text: tile.hasValue ? tile.parts(tile.current)[0] : ""
                color: tile.valueColor
                font.pixelSize: tile.dense ? 18 : 24
                font.bold: true
                font.features: { "tnum": 1 }
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                Layout.fillWidth: true
                text: tile.hasValue ? tile.parts(tile.current)[1] : ""
                horizontalAlignment: Text.AlignLeft
                color: tile.muted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        // A reading that is a state rather than a number.
        Label {
            Layout.fillWidth: true
            visible: !tile.hasValue
            text: tile.text
            horizontalAlignment: Text.AlignLeft
            color: tile.muted
            font.italic: true
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        // The meter. Mirroring flips its anchors, so it fills from the right
        // in right-to-left languages.
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 4
            visible: tile.hasValue
            radius: 2
            color: Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)
            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: parent.width * Math.max(0, Math.min(1, tile.fill))
                radius: 2
                color: tile.level > 0 ? tile.valueColor : tile.tint
                Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
            }
        }

        // Lowest, average and highest since the window opened.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            visible: tile.hasValue && !tile.dense
            spacing: 6
            Repeater {
                model: [
                    { name: qsTr("Low"), value: tile.minimum },
                    { name: qsTr("Avg"), value: tile.average },
                    { name: qsTr("High"), value: tile.maximum }
                ]
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 0
                    Label {
                        Layout.fillWidth: true
                        text: modelData.name
                        horizontalAlignment: Text.AlignLeft
                        color: tile.muted
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: tile.statNumber(modelData.value, translator.language)
                        horizontalAlignment: Text.AlignLeft
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        elide: Text.ElideRight
                    }
                }
            }
            Label {
                Layout.alignment: Qt.AlignBottom
                visible: tile.statsUnitShown
                text: tile.statsUnit
                color: tile.muted
                font.pixelSize: 10
            }
        }
    }
}
