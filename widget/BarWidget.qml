import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Report.js" as Report

BarWidget {
  id: root
  moduleName: "noir.rig"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // The latest reading, as Report.parse gives it; null until the first.
  property var reading: null
  property bool failed: false
  property bool popupOpen: false
  // Seconds between readings: closer together while the card is open.
  readonly property int every: popupOpen ? 2 : 3

  function close() { popupOpen = false }

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }
  // For the card; called inside its bindings, so a language switch still re-renders them.
  function tr(key) { return strings.t(key) }

  function fmt(value, decimals) { return Commons.I18n.formatNumber(value, decimals) }
  function pct(value) { return value === null || value === undefined ? "–" : fmt(Math.round(value), 0) + "%" }
  function temp(value) { return value === null || value === undefined ? "" : fmt(Math.round(value), 0) + " °C" }

  readonly property var cpu: reading ? reading.cpu : null
  readonly property var mem: reading ? reading.mem : null
  readonly property var gpu: reading ? reading.gpu : null
  readonly property string gpuText: !gpu ? "–" : (gpu.load === null && gpu.asleep) ? strings.t("asleep") : pct(gpu.load)

  // Each part in the color Rig gives it, from the theme's palette.
  property var palette: ({})
  readonly property color cpuColor: palette.accent || Commons.Color.accent
  readonly property color memColor: palette.magenta || Commons.Color.accent
  readonly property color gpuColor: palette.green || Commons.Color.accent

  function loadPalette(raw) {
    var out = {}
    var lines = String(raw || "").slice(0, 20000).split("\n")
    for (var i = 0; i < lines.length; i++) {
      var m = /^\s*([a-z_]{1,32})\s*=\s*"(#[0-9a-fA-F]{6}(?:[0-9a-fA-F]{2})?)"/.exec(lines[i])
      if (m) out[m[1]] = m[2]
    }
    palette = out
  }

  function heat(value) {
    if (value === null || value === undefined) return Commons.Color.popups.text
    return value >= 85 ? Commons.Color.urgent : value >= 75 ? Commons.Color.warning : Commons.Color.popups.text
  }

  FileView {
    id: paletteFile
    path: Commons.Color.currentThemePath + "/colors.toml"
    printErrors: false
    watchChanges: true
    onFileChanged: reload()
    onLoaded: root.loadPalette(text())
  }
  // A theme switch reloads the shell's colors; follow it.
  Connections {
    target: Commons.Color
    function onAccentChanged() { paletteFile.reload() }
  }

  Process {
    id: reader
    command: ["rig", "report", "--json"]
    stdout: StdioCollector {
      onStreamFinished: {
        var r = Report.parse(String(text))
        if (r) { root.reading = r; root.failed = false } else root.failed = true
      }
    }
    onExited: function(exitCode) { if (exitCode !== 0) root.failed = true }
  }

  // Rig samples for half a second per report, so a reading is skipped rather
  // than queued while the last is still running.
  Timer {
    interval: root.every * 1000
    running: true
    repeat: true
    triggeredOnStart: true
    onTriggered: if (!reader.running) reader.running = true
  }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.vertical ? "󰘚"
      : root.failed && !root.reading ? "󰘚 –"
      : strings.t("cpu") + " " + root.pct(root.cpu ? root.cpu.usage : null)
        + " · " + strings.t("ram") + " " + root.pct(root.mem ? root.mem.load : null)
        + " · " + strings.t("gpu") + " " + root.gpuText
    dimmed: root.failed && !root.reading
    tooltipText: root.failed && !root.reading ? strings.t("tooltip.missing")
      : strings.t("tooltip").arg(root.cpu ? root.fmt(Math.round(root.cpu.usage || 0), 0) : "–")
          .arg(root.mem ? root.fmt(Math.round(root.mem.load || 0), 0) : "–").arg(root.gpuText)
    onPressed: function(mouseButton) {
      if (mouseButton === Qt.MiddleButton) root.openRig()
      else root.popupOpen = !root.popupOpen
    }
  }

  function openRig() {
    if (root.bar) root.bar.run("omarchy-launch-or-focus rig")
    close()
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(340))
    contentHeight: popup.fittedContentHeight(card.implicitHeight)

    Card { id: card; w: root; width: parent.width }
  }
}
