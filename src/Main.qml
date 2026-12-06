import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import Rig

ApplicationWindow {
    id: win
    width: 1080
    height: 720
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    title: "Rig"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // 0 shows the summary of the machine, 1 the sensors table, 2 the graphs,
    // 3 the processes.
    property int mode: 1
    // Single-key shortcuts stand aside while the process filter or a dialog
    // has the keyboard.
    readonly property bool typing: processTable.typing
    readonly property bool onProcesses: mode === 3 && !typing
    // How far back the graphs reach, in seconds.
    readonly property var spans: [60, 300, 900, 1800]
    property int spanIndex: 1
    readonly property int span: spans[spanIndex]
    readonly property color panel: theme.colors.lighter_background
        || Qt.tint(theme.background, Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.05))
    readonly property color muted: theme.colors.dark_foreground || theme.colors.muted || theme.foreground
    readonly property int columnWidth: 112

    // Sampling slows down behind other windows rather than stopping, so the
    // lowest and highest still catch what ran meanwhile.
    onActiveChanged: backend.active = active

    // Callers pass translator.language, so their bindings re-render the
    // numbers in the new language's format when it changes.
    function format(value, decimals, unit, language) {
        return Number(value).toLocaleString(Qt.locale(), 'f', decimals) + " " + unit
    }

    function levelColor(level) {
        return level === 2 ? (theme.colors.red || theme.foreground)
             : level === 1 ? (theme.colors.yellow || theme.foreground)
             : theme.foreground
    }

    // Up and Down scroll, or on the processes move the selection.
    function move(rows, pixels) {
        if (win.mode === 3)
            processTable.moveSelection(rows)
        else
            win.scroll(pixels)
    }

    function scroll(by) {
        const view = win.mode === 0 ? summaryView : win.mode === 1 ? sensorList : graphsView
        // A ListView only estimates the height of rows it hasn't made yet, so
        // the ends are found by the view itself.
        if (view === sensorList && Math.abs(by) >= 1e9) {
            by > 0 ? sensorList.positionViewAtEnd() : sensorList.positionViewAtBeginning()
            return
        }
        // A ListView with sections doesn't start at 0: its top is originY.
        const top = view.originY
        const bottom = Math.max(top, top + view.contentHeight - view.height)
        view.contentY = Math.max(top, Math.min(bottom, view.contentY + by))
    }

    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; enabled: !win.typing; onActivated: backend.togglePause() }
    Shortcut { sequence: "R"; enabled: !win.typing; onActivated: backend.resetStatistics() }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.mode = 0 }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.mode = 1 }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.mode = 2 }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: win.mode = 3 }
    Shortcut { sequence: "Tab"; enabled: !win.typing; onActivated: win.mode = (win.mode + 1) % 4 }
    Shortcut { sequence: "-"; enabled: !win.typing; onActivated: win.spanIndex = Math.min(win.spans.length - 1, win.spanIndex + 1) }
    Shortcut { sequence: "+"; enabled: !win.typing; onActivated: win.spanIndex = Math.max(0, win.spanIndex - 1) }
    Shortcut { sequence: "="; enabled: !win.typing; onActivated: win.spanIndex = Math.max(0, win.spanIndex - 1) }
    Shortcut { sequence: "Down"; enabled: !processTable.endDialogOpen; onActivated: win.move(1, 48) }
    Shortcut { sequence: "Up"; enabled: !processTable.endDialogOpen; onActivated: win.move(-1, -48) }
    Shortcut { sequence: "PgDown"; enabled: !processTable.endDialogOpen; onActivated: win.move(15, win.height * 0.8) }
    Shortcut { sequence: "PgUp"; enabled: !processTable.endDialogOpen; onActivated: win.move(-15, -win.height * 0.8) }
    Shortcut { sequence: "Home"; enabled: !win.typing; onActivated: win.move(-1e6, -1e9) }
    Shortcut { sequence: "End"; enabled: !win.typing; onActivated: win.move(1e6, 1e9) }

    // The processes' own keys.
    Shortcut { sequence: "/"; enabled: win.onProcesses; onActivated: processTable.focusFilter() }
    Shortcut { sequence: "C"; enabled: win.onProcesses; onActivated: backend.processes.sortBy = "cpu" }
    Shortcut { sequence: "M"; enabled: win.onProcesses; onActivated: backend.processes.sortBy = "memory" }
    Shortcut { sequence: "N"; enabled: win.onProcesses; onActivated: backend.processes.sortBy = "name" }
    Shortcut { sequence: "P"; enabled: win.onProcesses; onActivated: backend.processes.sortBy = "pid" }
    Shortcut { sequence: "U"; enabled: win.onProcesses; onActivated: backend.processes.sortBy = "user" }
    Shortcut { sequence: "K"; enabled: win.onProcesses; onActivated: processTable.askToEnd() }
    Shortcut { sequence: "Del"; enabled: win.onProcesses; onActivated: processTable.askToEnd() }

    // Processes are only read while they're on screen.
    Binding {
        target: backend
        property: "processesShown"
        value: win.mode === 3
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // The views, and whether the numbers are live.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 16
                Layout.rightMargin: 20
                spacing: 16

                TabBar {
                    id: tabs
                    currentIndex: win.mode
                    background: Item {}
                    TabButton {
                        objectName: "summaryTab"
                        text: qsTr("Summary")
                        width: implicitWidth
                        focusPolicy: Qt.NoFocus
                        onClicked: win.mode = 0
                    }
                    TabButton {
                        objectName: "sensorsTab"
                        text: qsTr("Sensors")
                        width: implicitWidth
                        focusPolicy: Qt.NoFocus
                        onClicked: win.mode = 1
                    }
                    TabButton {
                        objectName: "graphsTab"
                        text: qsTr("Graphs")
                        width: implicitWidth
                        focusPolicy: Qt.NoFocus
                        onClicked: win.mode = 2
                    }
                    TabButton {
                        objectName: "processesTab"
                        text: qsTr("Processes")
                        width: implicitWidth
                        focusPolicy: Qt.NoFocus
                        onClicked: win.mode = 3
                    }
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 4
                    color: backend.paused ? win.muted : (theme.colors.green || theme.accent)
                }
                Label {
                    objectName: "status"
                    text: backend.paused ? qsTr("Paused")
                          : backend.active ? qsTr("Live, every second")
                          : qsTr("In the background, every %1 seconds").arg(backend.interval / 1000)
                    color: win.muted
                }
                Label {
                    text: qsTr("? for shortcuts")
                    color: win.muted
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || win.panel
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.mode

                // The summary: what's in the machine, a card per part.
                Item {
                    Flickable {
                        id: summaryView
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
                            width: summaryView.width - 40
                            columns: Math.max(1, Math.floor(width / 440))
                            columnSpacing: 16
                            rowSpacing: 16

                            Repeater {
                                model: backend.summary
                                delegate: Rectangle {
                                    id: card
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.alignment: Qt.AlignTop
                                    implicitHeight: cardContent.implicitHeight + 32
                                    radius: theme.radius
                                    color: win.panel

                                    ColumnLayout {
                                        id: cardContent
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 16
                                        spacing: 6

                                        Label {
                                            Layout.fillWidth: true
                                            Layout.bottomMargin: 4
                                            text: card.modelData.title
                                            color: theme.accent
                                            font.bold: true
                                            font.pixelSize: 15
                                            elide: Text.ElideRight
                                        }
                                        Repeater {
                                            model: card.modelData.rows
                                            delegate: RowLayout {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                spacing: 12
                                                Label {
                                                    Layout.preferredWidth: 150
                                                    Layout.alignment: Qt.AlignTop
                                                    text: modelData.label
                                                    color: win.muted
                                                    elide: Text.ElideRight
                                                }
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.value
                                                    wrapMode: Text.Wrap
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
                        color: win.muted
                    }
                }

                // The sensors: every reading, with its lowest, highest and
                // average since the window opened.
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 20
                        anchors.rightMargin: 20
                        anchors.topMargin: 12
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: qsTr("Sensor")
                                color: win.muted
                                font.bold: true
                            }
                            Repeater {
                                model: [qsTr("Current"), qsTr("Lowest"), qsTr("Highest"), qsTr("Average")]
                                delegate: Label {
                                    required property string modelData
                                    Layout.preferredWidth: win.columnWidth
                                    horizontalAlignment: Text.AlignRight
                                    text: modelData
                                    color: win.muted
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        ListView {
                            id: sensorList
                            objectName: "sensorList"
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            model: backend.sensors
                            ScrollBar.vertical: ScrollBar {}

                            // Rows are rebuilt when a sensor comes or goes (a GPU
                            // waking up); keep the place in the list across it.
                            property real keptY: 0
                            property bool keptEnd: false
                            Connections {
                                target: backend.sensors
                                function onModelAboutToBeReset() {
                                    sensorList.keptY = sensorList.contentY - sensorList.originY
                                    sensorList.keptEnd = sensorList.contentY > sensorList.originY && sensorList.atYEnd
                                }
                                function onModelReset() {
                                    Qt.callLater(() => {
                                        if (sensorList.keptEnd) {
                                            sensorList.positionViewAtEnd()
                                            return
                                        }
                                        sensorList.contentY = sensorList.originY
                                        win.scroll(sensorList.keptY)
                                    })
                                }
                            }

                            section.property: "section"
                            section.delegate: Item {
                                required property string section
                                width: ListView.view.width
                                height: 40
                                Label {
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.leftMargin: 12
                                    anchors.bottomMargin: 6
                                    text: section
                                    color: theme.accent
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                            }

                            delegate: Rectangle {
                                id: sensorRow
                                required property int index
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
                                width: ListView.view.width
                                height: 30
                                radius: Math.min(4, theme.radius)
                                color: index % 2 === 0 ? win.panel : "transparent"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 8

                                    Label {
                                        Layout.fillWidth: true
                                        text: sensorRow.label
                                        elide: Text.ElideRight
                                    }
                                    Label {
                                        visible: !sensorRow.hasValue
                                        Layout.preferredWidth: win.columnWidth * 4 + 24
                                        horizontalAlignment: Text.AlignRight
                                        text: sensorRow.text
                                        color: win.muted
                                        elide: Text.ElideRight
                                    }
                                    Repeater {
                                        model: sensorRow.hasValue ? [sensorRow.current, sensorRow.minimum,
                                                                     sensorRow.maximum, sensorRow.average] : []
                                        delegate: Label {
                                            required property int index
                                            required property real modelData
                                            Layout.preferredWidth: win.columnWidth
                                            horizontalAlignment: Text.AlignRight
                                            text: win.format(modelData, sensorRow.decimals, sensorRow.unit, translator.language)
                                            color: index === 0 ? win.levelColor(sensorRow.level)
                                                               : theme.foreground
                                            font.bold: index === 0
                                            font.features: { "tnum": 1 }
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
                        color: win.muted
                    }
                }

                // The graphs: each temperature, and each drive's and network
                // card's traffic, over the last few minutes.
                Item {
                    Flickable {
                        id: graphsView
                        objectName: "graphsView"
                        anchors.fill: parent
                        contentHeight: graphsContent.implicitHeight + 40
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {}

                        ColumnLayout {
                            id: graphsContent
                            x: 20
                            y: 16
                            width: graphsView.width - 40
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Label {
                                    objectName: "spanLabel"
                                    text: qsTr("Last %Ln minutes", "", win.span / 60)
                                    font.bold: true
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("- and + show more or less")
                                    color: win.muted
                                    elide: Text.ElideRight
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: Math.max(1, Math.floor(width / 420))
                                columnSpacing: 16
                                rowSpacing: 16

                                Repeater {
                                    model: backend.sensors.graphed
                                    delegate: Rectangle {
                                        id: graphCard
                                        objectName: "graphCard"
                                        required property var modelData
                                        readonly property string unit: modelData.unit
                                        readonly property bool degrees: unit === "°C"
                                        // Temperatures to a tenth; rates as the sensors table has them.
                                        readonly property int decimals: degrees ? 1 : modelData.decimals
                                        Layout.fillWidth: true
                                        implicitHeight: 210
                                        radius: theme.radius
                                        color: win.panel

                                        ColumnLayout {
                                            anchors.fill: parent
                                            anchors.margins: 14
                                            spacing: 2

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: 8
                                                Label {
                                                    Layout.fillWidth: true
                                                    text: graphCard.modelData.section + " · " + graphCard.modelData.label
                                                    // Explicit, so mirroring takes it to the right
                                                    // even while the text itself is English.
                                                    horizontalAlignment: Text.AlignLeft
                                                    elide: Text.ElideRight
                                                    font.bold: true
                                                }
                                                Label {
                                                    text: graph.hasData
                                                          ? win.format(graph.current, graphCard.decimals, graphCard.unit, translator.language) : ""
                                                    color: graphCard.degrees
                                                           ? win.levelColor(backend.sensors.temperatureLevel(graph.current))
                                                           : theme.foreground
                                                    font.bold: true
                                                    font.pixelSize: 18
                                                    font.features: { "tnum": 1 }
                                                }
                                            }
                                            Label {
                                                Layout.fillWidth: true
                                                text: graph.hasData
                                                      ? qsTr("Lowest %1 · Highest %2")
                                                            .arg(win.format(graph.lowest, graphCard.decimals, graphCard.unit, translator.language))
                                                            .arg(win.format(graph.highest, graphCard.decimals, graphCard.unit, translator.language))
                                                      : qsTr("Collecting readings…")
                                                horizontalAlignment: Text.AlignLeft
                                                color: win.muted
                                                elide: Text.ElideRight
                                            }
                                            HistoryGraph {
                                                id: graph
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                Layout.topMargin: 8
                                                source: backend.sensors
                                                key: graphCard.modelData.key
                                                span: win.span
                                                unit: graphCard.unit
                                                // Rates in their own color, so they read apart
                                                // from temperatures at a glance.
                                                lineColor: !graphCard.degrees ? (theme.colors.cyan || theme.accent)
                                                           : graph.hasData && backend.sensors.temperatureLevel(graph.current) > 0
                                                           ? win.levelColor(backend.sensors.temperatureLevel(graph.current))
                                                           : theme.accent
                                                hotColor: theme.colors.red || theme.foreground
                                                gridColor: theme.colors.selection || win.muted
                                                textColor: win.muted
                                            }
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
                        color: win.muted
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: backend.sensors.count === 0
                        text: qsTr("Reading the sensors…")
                        color: win.muted
                    }
                }

                // The processes: what's running, and what it uses.
                ProcessTable {
                    id: processTable
                    muted: win.muted
                    panel: win.panel
                    rightToLeft: win.rightToLeft
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "1", action: qsTr("Show the summary") },
                    { keys: "2", action: qsTr("Show the sensors") },
                    { keys: "3", action: qsTr("Show the graphs") },
                    { keys: "4", action: qsTr("Show the processes") },
                    { keys: "Tab", action: qsTr("Switch between them") },
                    { keys: "- +", action: qsTr("Show more or less time in the graphs") },
                    { keys: "Space", action: qsTr("Pause or resume the readings") },
                    { keys: "R", action: qsTr("Reset lowest, highest and average") },
                    { keys: "↑ ↓", action: qsTr("Scroll, or move through the processes") },
                    { keys: "/", action: qsTr("Filter the processes") },
                    { keys: "C M N P U", action: qsTr("Sort processes by CPU, memory, name, ID or user") },
                    { keys: "K", action: qsTr("End the selected process") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 96
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
