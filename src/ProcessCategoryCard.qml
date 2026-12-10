import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// One kind of process at a glance: a ring for its share of the memory the
// processes use, how many there are, their memory and CPU, and its two
// biggest apps or services. Clicking the card narrows the table to it, and
// clicking an app or service narrows it to that one.
Rectangle {
    id: card

    // { key, count, cpu, memory, share, cpuLevel, memoryLevel, groups }
    required property var summary
    required property color panel
    required property color muted
    // The process table, for its number formats and level colors.
    required property var view
    // The category and group the table is narrowed to.
    property string category
    property string group

    readonly property string key: summary.key
    readonly property bool active: category === key
    readonly property bool dimmed: category !== "" && !active
    readonly property color tint: card.view.categoryColor(key)
    // Room for the ring and the apps' sizes; narrower, the names come first.
    readonly property bool roomy: width >= 190

    signal picked(string group)

    // Sizes short enough to leave an app's name room: 832 MiB, 3.5 GiB.
    function compactSize(bytes, language) {
        const mib = bytes / 1048576
        return mib >= 1024 ? (mib / 1024).toLocaleString(Qt.locale(), 'f', 1) + " GiB"
                           : mib.toLocaleString(Qt.locale(), 'f', 0) + " MiB"
    }

    function faint(color, alpha) {
        return Qt.rgba(color.r, color.g, color.b, alpha)
    }

    implicitHeight: layout.implicitHeight + 24
    radius: theme.radius
    color: hover.hovered && !active ? Qt.tint(panel, faint(tint, 0.06)) : panel
    border.width: active ? 2 : 0
    border.color: tint
    opacity: dimmed && !hover.hovered ? 0.55 : 1
    clip: true
    Behavior on opacity { NumberAnimation { duration: 150 } }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: card.picked("") }

    // The kind's color as a thin edge along the top, as on the other tabs.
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
        anchors.margins: 12
        anchors.topMargin: 14
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            // Too narrow for a ring beside the numbers, the numbers win.
            RingGauge {
                visible: card.roomy
                Layout.preferredWidth: 56
                Layout.preferredHeight: 56
                fraction: card.summary.share
                color: card.tint
                muted: card.muted
                thickness: 6
                value: Math.round(100 * card.summary.share) + "%"
                unit: "RAM"
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                // The name, and how many processes it has.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        text: card.view.categoryTitle(card.key)
                        font.bold: true
                        font.pixelSize: 14
                        elide: Text.ElideRight
                    }
                    Label {
                        objectName: "categoryCount"
                        text: card.summary.count.toLocaleString(Qt.locale(), 'f', 0)
                        color: card.muted
                        font.pixelSize: 12
                        font.features: { "tnum": 1 }
                        ToolTip.text: qsTr("%Ln processes", "", card.summary.count)
                        ToolTip.visible: countHover.hovered
                        ToolTip.delay: 400
                        HoverHandler { id: countHover }
                    }
                }
                // Memory and CPU, each in its level's color.
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: card.view.size(card.summary.memory, translator.language)
                    color: card.view.levelColor(card.summary.memoryLevel)
                    font.bold: true
                    font.pixelSize: 13
                    font.features: { "tnum": 1 }
                    elide: Text.ElideRight
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignLeft
                    text: qsTr("CPU %1").arg(card.view.percent(card.summary.cpu, translator.language))
                    color: card.view.levelColor(card.summary.cpuLevel)
                    font.bold: card.summary.cpuLevel > 0
                    font.pixelSize: 12
                    font.features: { "tnum": 1 }
                    elide: Text.ElideRight
                }
            }
        }

        // Its biggest apps or services, each a way straight to its processes.
        Repeater {
            model: card.summary.groups.slice(0, 2)
            delegate: Rectangle {
                id: member
                objectName: "categoryGroup"
                required property var modelData
                readonly property bool chosen: card.active && card.group === modelData.name
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                radius: Math.min(6, theme.radius)
                color: chosen ? card.faint(card.tint, 0.22)
                     : memberHover.hovered ? card.faint(card.tint, 0.12) : card.faint(theme.foreground, 0.04)

                HoverHandler { id: memberHover; cursorShape: Qt.PointingHandCursor }
                // Takes the tap before the card under it does.
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    grabPermissions: PointerHandler.TakeOverForbidden
                    onTapped: card.picked(member.chosen ? "" : member.modelData.name)
                }

                RowLayout {
                    id: memberRow
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 6
                    Label {
                        id: memberName
                        objectName: "categoryGroupName"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignLeft
                        text: member.modelData.name
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    // How many there are gives way first, so the name reads whole.
                    Label {
                        id: memberCount
                        objectName: "categoryGroupCount"
                        visible: card.roomy && member.modelData.count > 1
                                 && memberName.implicitWidth + implicitWidth + memberSize.implicitWidth
                                    + 2 * memberRow.spacing <= memberRow.width
                        text: "×" + member.modelData.count
                        color: card.muted
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                    }
                    Label {
                        id: memberSize
                        visible: card.roomy
                        text: card.compactSize(member.modelData.memory, translator.language)
                        color: card.muted
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
        // Cards line up whether a kind has two apps, one or none.
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(0, 2 - card.summary.groups.length) * 32
        }
    }
}
