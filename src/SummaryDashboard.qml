import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The summary: what's in the machine, a card per part, led by what the part
// is (the processor's model, the installed memory), with the details below
// as tiles.
Item {
    id: summary

    required property color panel
    required property color muted

    readonly property alias view: flick

    Flickable {
        id: flick
        objectName: "summaryView"
        anchors.fill: parent
        contentHeight: cards.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        GridLayout {
            id: cards
            x: 20
            y: 20
            width: flick.width - 40
            columns: Math.max(1, Math.floor((width + 16) / 476))
            columnSpacing: 16
            rowSpacing: 16

            Repeater {
                model: backend.summary
                delegate: PartCard {
                    id: card
                    objectName: "summaryCard"
                    required property var modelData
                    readonly property var details: (modelData.rows || []).filter(
                        r => r.label !== card.modelData.headlineLabel)

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: 1
                    kind: modelData.kind || ""
                    title: modelData.title
                    subtitle: modelData.headline || ""
                    subtitleLarge: true
                    panel: summary.panel
                    muted: summary.muted

                    GridLayout {
                        id: tiles
                        Layout.fillWidth: true
                        columns: Math.max(1, Math.floor((width + columnSpacing) / (170 + columnSpacing)))
                        columnSpacing: 10
                        rowSpacing: 10

                        Repeater {
                            model: card.details
                            delegate: Rectangle {
                                id: tile
                                required property var modelData
                                // A long value, such as a drive's model and size,
                                // takes the whole row.
                                readonly property bool wide: modelData.value.length > 24
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                Layout.columnSpan: wide ? tiles.columns : 1
                                implicitHeight: tileContent.implicitHeight + 20
                                radius: Math.min(4, theme.radius)
                                color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.55)

                                ColumnLayout {
                                    id: tileContent
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 2
                                    Label {
                                        Layout.fillWidth: true
                                        text: tile.modelData.label
                                        horizontalAlignment: Text.AlignLeft
                                        color: summary.muted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        text: tile.modelData.value
                                        horizontalAlignment: Text.AlignLeft
                                        font.pixelSize: 14
                                        font.bold: true
                                        wrapMode: Text.Wrap
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: backend.summary.length === 0
        text: qsTr("Reading the hardware…")
        color: summary.muted
    }
}
