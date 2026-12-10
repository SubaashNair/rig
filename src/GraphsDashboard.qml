import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Rig

// The graphs: each temperature, and each drive's and network card's traffic,
// over the last few minutes, as cards in their part's color.
Item {
    id: graphs

    required property color panel
    required property color muted
    required property var format
    required property var levelColor
    required property int span

    readonly property alias view: flick

    Flickable {
        id: flick
        objectName: "graphsView"
        anchors.fill: parent
        contentHeight: content.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            x: 20
            y: 16
            width: flick.width - 40
            spacing: 14

            // How far back the graphs reach, as a row of choices.
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Label {
                    objectName: "spanLabel"
                    text: qsTr("Last %Ln minutes", "", graphs.span / 60)
                    font.bold: true
                    font.pixelSize: 15
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("- and + show more or less")
                    horizontalAlignment: Text.AlignLeft
                    color: graphs.muted
                    elide: Text.ElideRight
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: Math.max(1, Math.floor((width + 16) / 336))
                columnSpacing: 16
                rowSpacing: 16

                Repeater {
                    model: backend.sensors.graphed
                    delegate: PartCard {
                        id: graphCard
                        objectName: "graphCard"
                        required property var modelData
                        readonly property string unit: modelData.unit
                        readonly property bool degrees: unit === "°C"
                        // Temperatures to a tenth; rates as the sensors have them.
                        readonly property int decimals: degrees ? 1 : modelData.decimals
                        readonly property int nowLevel: degrees && graph.hasData
                            ? backend.sensors.temperatureLevel(graph.current) : 0
                        readonly property color hue: nowLevel > 0 ? graphs.levelColor(nowLevel) : tint
                        // The number and the unit apart, so the ring can set
                        // the number large; the unit is the one formatting
                        // chose (KB/s or MB/s).
                        readonly property var now: {
                            if (!graph.hasData)
                                return ["–", ""]
                            const shown = graphs.format(graph.current, decimals, unit, translator.language)
                            const space = shown.lastIndexOf(" ")
                            return space < 0 ? [shown, ""] : [shown.slice(0, space), shown.slice(space + 1)]
                        }

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 290
                        stretch: true
                        kind: modelData.kind || ""
                        title: modelData.label
                        subtitle: modelData.section
                        panel: graphs.panel
                        muted: graphs.muted

                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            // The last few minutes, as cells behind the ring.
                            HistoryGraph {
                                id: graph
                                anchors.fill: parent
                                pixelated: true
                                cell: 9
                                opacity: 0.6
                                source: backend.sensors
                                key: graphCard.modelData.key
                                span: graphs.span
                                unit: graphCard.unit
                                lineColor: graphCard.hue
                                hotColor: theme.colors.red || theme.foreground
                            }

                            RingGauge {
                                objectName: "ringGauge"
                                anchors.centerIn: parent
                                width: Math.min(parent.height, 168)
                                height: width
                                // Temperatures from 20 to 100 °C; a rate against
                                // the busiest moment in view.
                                fraction: !graph.hasData ? 0
                                    : graphCard.degrees ? (graph.current - 20) / 80
                                    : graph.highest > 0 ? graph.current / graph.highest : 0
                                color: graphCard.hue
                                disc: Qt.rgba(graphs.panel.r, graphs.panel.g, graphs.panel.b, 0.94)
                                muted: graphs.muted
                                value: graphCard.now[0]
                                unit: graphCard.now[1]
                            }
                        }

                        // Lowest and highest in view.
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 16
                            Label {
                                visible: !graph.hasData
                                text: qsTr("Collecting readings…")
                                color: graphs.muted
                            }
                            Repeater {
                                model: graph.hasData ? [
                                    { name: qsTr("Low"), value: graph.lowest },
                                    { name: qsTr("High"), value: graph.highest }
                                ] : []
                                delegate: RowLayout {
                                    required property var modelData
                                    spacing: 6
                                    Label {
                                        text: modelData.name
                                        color: graphs.muted
                                        font.pixelSize: 12
                                    }
                                    Label {
                                        text: graphs.format(modelData.value, graphCard.decimals, graphCard.unit,
                                                            translator.language)
                                        font.pixelSize: 12
                                        font.bold: true
                                        font.features: { "tnum": 1 }
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: backend.sensors.count > 0 && backend.sensors.graphed.length === 0
        text: qsTr("This machine reports nothing to graph")
        color: graphs.muted
    }
    Label {
        anchors.centerIn: parent
        visible: backend.sensors.count === 0
        text: qsTr("Reading the sensors…")
        color: graphs.muted
    }
}
