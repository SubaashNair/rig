import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Rig

// The sensors as a dashboard: a card per part of the machine, and in it a
// tile per reading with its current value, a meter, and its lowest, average
// and highest since the window opened.
Item {
    id: dashboard

    required property color panel
    required property color muted
    // The window's number formatting and alarm colors, shared with the graphs.
    required property var format
    required property var levelColor

    readonly property alias view: flick

    Flickable {
        id: flick
        objectName: "sensorView"
        anchors.fill: parent
        contentHeight: cards.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        GridLayout {
            id: cards
            objectName: "sensorCards"
            x: 20
            y: 20
            width: flick.width - 40
            columns: Math.max(1, Math.floor((width + 16) / 476))
            columnSpacing: 16
            rowSpacing: 16

            Repeater {
                model: backend.sensors.sections
                delegate: PartCard {
                    id: card
                    objectName: "sensorCard"
                    required property var modelData
                    // A part with many readings, like a processor's threads,
                    // takes the whole row and smaller tiles.
                    readonly property bool dense: rows.count > 12
                    readonly property int hottestLevel: isNaN(rows.hottest) ? 0
                        : backend.sensors.temperatureLevel(rows.hottest)

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.alignment: Qt.AlignTop
                    Layout.columnSpan: rows.count > 8 ? cards.columns : 1
                    Layout.preferredWidth: 1
                    kind: modelData.kind
                    title: modelData.title
                    subtitle: qsTr("%Ln sensors", "", rows.count)
                    panel: dashboard.panel
                    muted: dashboard.muted
                    // The hottest reading in the part.
                    pillText: isNaN(rows.hottest) ? "" : dashboard.format(rows.hottest, 1, "°C", translator.language)
                    pillColor: hottestLevel > 0 ? dashboard.levelColor(hottestLevel) : tint

                    SensorSection {
                        id: rows
                        source: backend.sensors
                        section: card.modelData.title
                    }

                    GridLayout {
                        id: tiles
                        Layout.fillWidth: true
                        readonly property int tileWidth: card.dense ? 150 : 190
                        columns: Math.max(1, Math.floor((width + columnSpacing) / (tileWidth + columnSpacing)))
                        columnSpacing: 10
                        rowSpacing: 10

                        Repeater {
                            model: rows
                            delegate: SensorTile {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                dense: card.dense
                                tint: card.tint
                                muted: dashboard.muted
                                format: dashboard.format
                                levelColor: dashboard.levelColor
                            }
                        }
                    }
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: backend.sensors.count === 0
        text: qsTr("Reading the sensors…")
        color: dashboard.muted
    }
}
