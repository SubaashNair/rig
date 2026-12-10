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

    // Sampling slows down behind other windows rather than stopping, so the
    // lowest and highest still catch what ran meanwhile.
    onActiveChanged: backend.active = active

    // Callers pass translator.language, so their bindings re-render the
    // numbers in the new language's format when it changes.
    function format(value, decimals, unit, language) {
        return backend.sensors.format(value, decimals, unit)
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
        const view = win.mode === 0 ? summaryDashboard.view : win.mode === 1 ? sensorDashboard.view : graphsDashboard.view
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
                SummaryDashboard {
                    id: summaryDashboard
                    panel: win.panel
                    muted: win.muted
                }

                // The sensors: a card per part, a tile per reading, with
                // its lowest, average and highest since the window opened.
                SensorDashboard {
                    id: sensorDashboard
                    panel: win.panel
                    muted: win.muted
                    format: win.format
                    levelColor: win.levelColor
                }

                // The graphs: each temperature, and each drive's and network
                // card's traffic, over the last few minutes.
                GraphsDashboard {
                    id: graphsDashboard
                    panel: win.panel
                    muted: win.muted
                    format: win.format
                    levelColor: win.levelColor
                    span: win.span
                }

                // The processes: what's running, and what it uses.
                ProcessTable {
                    id: processTable
                    muted: win.muted
                    panel: win.panel
                    rightToLeft: win.rightToLeft
                    covered: help.opened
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
                    { keys: "Esc", action: qsTr("Step back out of a kind of process") },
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
