import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The running processes: filter them, sort them, and end the selected one.
// Until a process is picked, the selection is the top row, whatever is
// there; once picked, it follows that process as the order shifts, and goes
// back to the top when it exits.
Item {
    id: table

    required property color muted
    required property color panel
    required property bool rightToLeft
    // While a popup of the window's, such as the shortcuts, is over the table,
    // Escape closes that rather than stepping out of a kind of process.
    property bool covered: false

    // While the filter or the dialog has the keyboard, the window's
    // single-key shortcuts stand aside, or typing a Q would quit.
    readonly property bool typing: filterField.activeFocus || endDialog.opened
    readonly property bool endDialogOpen: endDialog.opened
    readonly property var processes: backend.processes
    // The process picked with the keys or the mouse, or -1 for the top row.
    property int selectedPid: -1
    property string message: ""
    // Counts the model's rebuilds, for bindings that read it through get().
    property int revision: 0

    Connections {
        target: table.processes
        function onUpdated() { table.revision++ }
    }

    function moveSelection(by) {
        if (list.count === 0)
            return
        const from = list.currentIndex < 0 ? 0 : list.currentIndex
        select(Math.max(0, Math.min(list.count - 1, from + by)))
    }

    function select(row) {
        list.currentIndex = row
        const picked = processes.get(row)
        selectedPid = picked.pid !== undefined ? picked.pid : -1
    }

    function focusFilter() {
        filterField.forceActiveFocus()
        filterField.selectAll()
    }

    function askToEnd() {
        const target = processes.get(list.currentIndex)
        if (target.pid === undefined)
            return
        endDialog.target = target
        endDialog.open()
    }

    // The process was fixed when the dialog opened, by its ID and when it
    // started, so a reshuffled list can't change which one is ended.
    function end(force) {
        const target = endDialog.target
        endDialog.close()
        table.message = backend.endProcess(target.pid, target.started, target.name, force)
        messageTimer.restart()
    }

    // Callers pass translator.language, so their bindings re-render the
    // numbers in the new language's format when it changes.
    function percent(value, language) {
        return value.toLocaleString(Qt.locale(), 'f', 1) + " %"
    }

    function size(bytes, language) {
        const mib = bytes / 1048576
        return mib >= 1024 ? (mib / 1024).toLocaleString(Qt.locale(), 'f', 2) + " GiB"
                           : mib.toLocaleString(Qt.locale(), 'f', 1) + " MiB"
    }

    // Light use in green, moderate in yellow, heavy in red.
    function levelColor(level) {
        return level === 2 ? (theme.colors.red || theme.foreground)
             : level === 1 ? (theme.colors.yellow || theme.foreground)
             : (theme.colors.green || theme.accent)
    }

    // A value in a pill of its level's color, filled from the start as far as
    // the value goes, so the heavy rows stand out as the list scrolls by.
    component UsagePill: Rectangle {
        id: pill
        property string text
        property int level
        // How far the fill reaches, from 0 to 1.
        property real fraction
        readonly property color hue: table.levelColor(level)
        implicitHeight: 22
        radius: height / 2
        color: Qt.rgba(hue.r, hue.g, hue.b, 0.10)
        border.color: Qt.rgba(hue.r, hue.g, hue.b, level > 0 ? 0.45 : 0.20)
        clip: true

        // Too little to fill reads as nothing, rather than as a sliver.
        Rectangle {
            readonly property real reach: pill.width * Math.max(0, Math.min(1, pill.fraction))
            visible: reach >= pill.height / 2 || pill.level > 0
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(pill.height, reach)
            radius: pill.radius
            color: Qt.rgba(pill.hue.r, pill.hue.g, pill.hue.b, 0.42)
        }
        Label {
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: pill.text
            color: pill.hue
            font.bold: pill.level > 0
            font.features: { "tnum": 1 }
        }
    }

    Timer {
        id: messageTimer
        interval: 6000
        onTriggered: table.message = ""
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: endDialog.opened
        onActivated: table.end(false)
    }

    // Escape steps back out: from an app to its kind, from a kind to everything.
    Shortcut {
        sequence: "Escape"
        enabled: table.visible && !table.typing && !table.covered && table.processes.category !== ""
        onActivated: table.processes.narrow(table.processes.group !== "" ? table.processes.category : "")
    }

    // Green, yellow and red already say how heavy use is, so the kinds of
    // process take the theme's other colors.
    function categoryColor(key) {
        switch (key) {
        case "apps": return theme.accent
        case "terminals": return theme.colors.magenta || theme.accent
        case "background": return theme.colors.cyan || theme.accent
        case "desktop": return theme.colors.orange || theme.accent
        default: return theme.colors.dark_foreground || theme.colors.muted || theme.foreground
        }
    }

    function categoryTitle(key) {
        switch (key) {
        case "apps": return qsTr("Apps")
        case "terminals": return qsTr("Terminals")
        case "background": return qsTr("Background")
        case "desktop": return qsTr("Desktop")
        case "system": return qsTr("System")
        default: return key
        }
    }

    // The table narrowed to a kind, or one app or service in it, picked on
    // the cards; picking it again goes back to everything.
    function narrow(category, group) {
        if (group === "" && processes.category === category && processes.group === "")
            processes.narrow("")
        else
            processes.narrow(category, group)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            TextField {
                id: filterField
                objectName: "filterField"
                Layout.fillWidth: true
                Layout.maximumWidth: 480
                placeholderText: qsTr("Filter by name, command, user or ID")
                Material.roundedScale: theme.radius
                onTextChanged: table.processes.filter = text
                Keys.onEscapePressed: {
                    if (text !== "")
                        text = ""
                    else
                        table.forceActiveFocus()
                }
                Keys.onReturnPressed: table.forceActiveFocus()
                Keys.onEnterPressed: table.forceActiveFocus()
            }
            // What the cards narrowed the table to; clicking it shows everything.
            Rectangle {
                id: narrowChip
                objectName: "narrowChip"
                readonly property color tint: table.categoryColor(table.processes.category)
                visible: table.processes.category !== ""
                Layout.preferredHeight: 30
                Layout.preferredWidth: chipRow.implicitWidth + 24
                Layout.maximumWidth: 360
                radius: 15
                color: Qt.rgba(tint.r, tint.g, tint.b, chipHover.hovered ? 0.24 : 0.14)
                border.color: Qt.rgba(tint.r, tint.g, tint.b, 0.45)

                HoverHandler { id: chipHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: table.processes.narrow("") }

                RowLayout {
                    id: chipRow
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        text: table.categoryTitle(table.processes.category)
                              + (table.processes.group !== "" ? " › " + table.processes.group : "")
                        color: narrowChip.tint
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Label {
                        text: "✕"
                        color: narrowChip.tint
                    }
                }
            }
            Item { Layout.fillWidth: true }
            // What the colors of the CPU and memory pills mean.
            Repeater {
                model: [
                    { level: 0, name: qsTr("Light") },
                    { level: 1, name: qsTr("Moderate") },
                    { level: 2, name: qsTr("Heavy") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 6
                    Rectangle {
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: table.levelColor(modelData.level)
                    }
                    Label {
                        text: modelData.name
                        color: table.muted
                        font.pixelSize: 12
                    }
                }
            }
            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: theme.colors.selection || table.muted
            }
            Label {
                objectName: "processCount"
                text: table.processes.filter.trim() !== "" || table.processes.category !== ""
                      ? qsTr("%1 of %2 shown").arg(table.processes.count).arg(table.processes.total)
                      : qsTr("%Ln processes", "", table.processes.total)
                color: table.muted
            }
        }

        // A card per kind of process that has any running.
        RowLayout {
            objectName: "processCategories"
            Layout.fillWidth: true
            Layout.bottomMargin: 4
            spacing: 10
            // A fixed list, so the cards stay put as the numbers change.
            Repeater {
                model: ["apps", "terminals", "background", "desktop", "system"]
                delegate: ProcessCategoryCard {
                    required property string modelData
                    objectName: "category_" + modelData
                    visible: summary.count > 0
                    Layout.fillWidth: true
                    // Equal widths, whatever each one holds.
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    summary: table.processes.categories.find(c => c.key === modelData)
                             || { key: modelData, count: 0, cpu: 0, memory: 0, share: 0,
                                  cpuLevel: 0, memoryLevel: 0, groups: [] }
                    view: table
                    panel: table.panel
                    muted: table.muted
                    category: table.processes.category
                    group: table.processes.group
                    onPicked: group => table.narrow(modelData, group)
                }
            }
        }

        // The column titles sort by their column; the arrow marks the one in use.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            spacing: 8

            Repeater {
                model: [
                    { key: "name", title: qsTr("Name"), width: -1, descending: false },
                    { key: "user", title: qsTr("User"), width: 120, descending: false },
                    { key: "pid", title: qsTr("ID"), width: 80, descending: false },
                    { key: "cpu", title: qsTr("CPU"), width: 100, descending: true },
                    { key: "memory", title: qsTr("Memory"), width: 120, descending: true }
                ]
                delegate: Label {
                    required property var modelData
                    readonly property bool sorted: table.processes.sortBy === modelData.key
                    Layout.fillWidth: modelData.width < 0
                    Layout.preferredWidth: modelData.width < 0 ? 100 : modelData.width
                    horizontalAlignment: modelData.width < 0 || modelData.key === "user" ? Text.AlignLeft : Text.AlignRight
                    text: modelData.title + (sorted ? (modelData.descending ? " ▾" : " ▴") : "")
                    color: sorted ? theme.accent : table.muted
                    font.bold: true
                    elide: Text.ElideRight
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: table.processes.sortBy = parent.modelData.key
                    }
                }
            }
        }

        ListView {
            id: list
            objectName: "processList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: table.processes
            highlightMoveDuration: 0
            keyNavigationEnabled: false
            ScrollBar.vertical: ScrollBar {}

            // A new order resets the list; put the selection back on the same
            // process, wherever it went, or keep the place when nothing is
            // selected.
            property real keptY: 0
            Connections {
                target: table.processes
                function onModelAboutToBeReset() {
                    list.keptY = list.contentY
                }
                function onModelReset() {
                    const row = table.processes.rowOf(table.selectedPid)
                    if (row >= 0) {
                        list.currentIndex = row
                        return
                    }
                    // Nothing picked, or the picked process exited: the top
                    // row, at the place in the list the reader was at. The
                    // model's count, as the list's lags behind a reset.
                    table.selectedPid = -1
                    list.currentIndex = table.processes.count > 0 ? 0 : -1
                    list.contentY = Math.min(list.keptY, Math.max(0, list.contentHeight - list.height))
                }
            }

            delegate: Rectangle {
                id: processRow
                required property int index
                required property int pid
                required property string name
                required property string user
                required property string command
                required property real cpu
                required property real memory
                required property real memoryShare
                required property int cpuLevel
                required property int memoryLevel
                width: ListView.view.width
                height: 34
                radius: Math.min(4, theme.radius)
                color: ListView.isCurrentItem ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.22)
                       : index % 2 === 0 ? table.panel : "transparent"

                // The selected row's bar, at the start of the row.
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 3
                    visible: processRow.ListView.isCurrentItem
                    color: theme.accent
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: table.select(processRow.index)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    // The name, then the command that started it, faded.
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 100
                        spacing: 10
                        Label {
                            Layout.maximumWidth: parent.width * 0.6
                            text: processRow.name
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            text: processRow.command !== processRow.name ? processRow.command : ""
                            color: table.muted
                            elide: Text.ElideRight
                        }
                    }
                    Label {
                        Layout.preferredWidth: 120
                        horizontalAlignment: Text.AlignLeft
                        text: processRow.user
                        color: table.muted
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.preferredWidth: 80
                        horizontalAlignment: Text.AlignRight
                        text: processRow.pid
                        color: table.muted
                        font.features: { "tnum": 1 }
                    }
                    // Half the machine fills the CPU pill; a fifth of the
                    // memory fills the memory one, as anything past that is
                    // already heavy.
                    UsagePill {
                        objectName: "cpuPill"
                        Layout.preferredWidth: 100
                        text: table.percent(processRow.cpu, translator.language)
                        level: processRow.cpuLevel
                        fraction: processRow.cpu / 50
                    }
                    UsagePill {
                        objectName: "memoryPill"
                        Layout.preferredWidth: 120
                        text: table.size(processRow.memory, translator.language)
                        level: processRow.memoryLevel
                        fraction: processRow.memoryShare / 20
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                visible: list.count === 0
                text: table.processes.total === 0 ? qsTr("Reading the processes…")
                      : table.processes.filter.trim() !== "" ? qsTr("Nothing matches “%1”").arg(table.processes.filter.trim())
                      : qsTr("None of these are running now")
                color: table.muted
            }
        }

        // What happened to the last process ended, and a way to end the
        // selected one with the mouse as well as with K or Delete.
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Label {
                objectName: "processMessage"
                Layout.fillWidth: true
                text: table.message
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.Wrap
                color: theme.accent
            }
            Button {
                id: endSelected
                objectName: "endSelectedButton"
                // Read again after every sample, as the row may now hold another process.
                readonly property var target: table.revision >= 0 && list.currentIndex >= 0
                                              ? table.processes.get(list.currentIndex) : ({})
                visible: target.pid !== undefined
                text: qsTr("End %1…").arg(target.name || "")
                flat: true
                focusPolicy: Qt.NoFocus
                Layout.maximumWidth: 320
                Material.roundedScale: theme.radius
                Material.foreground: theme.colors.red || theme.foreground
                onClicked: table.askToEnd()
            }
        }
    }

    Dialog {
        id: endDialog
        objectName: "endDialog"
        property var target: ({})
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        title: qsTr("End %1?").arg(target.name || "")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection || table.muted
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: table.rightToLeft
            LayoutMirroring.childrenInherit: true

            // A width to wrap in: a Label's own is its text on one line,
            // which would stretch the dialog across the window.
            Label {
                Layout.preferredWidth: 440
                horizontalAlignment: Text.AlignLeft
                wrapMode: Text.Wrap
                text: qsTr("Ending asks it to quit, so it can save its work first. Force quit stops it at once, and anything unsaved in it is lost.")
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                text: qsTr("Process ID %1").arg(endDialog.target.pid || "")
                color: table.muted
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 8
                spacing: 8
                Item { Layout.fillWidth: true }
                Button {
                    text: qsTr("Cancel")
                    flat: true
                    Material.roundedScale: theme.radius
                    onClicked: endDialog.close()
                }
                Button {
                    objectName: "forceButton"
                    text: qsTr("Force quit")
                    flat: true
                    Material.roundedScale: theme.radius
                    Material.foreground: theme.colors.red || theme.foreground
                    onClicked: table.end(true)
                }
                Button {
                    id: endButton
                    objectName: "endButton"
                    text: qsTr("End")
                    highlighted: true
                    Material.roundedScale: theme.radius
                    onClicked: table.end(false)
                    contentItem: Label {
                        text: endButton.text
                        font: endButton.font
                        color: theme.accentForeground
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
    }
}
