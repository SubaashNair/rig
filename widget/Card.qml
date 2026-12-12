import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Report.js" as Report

// The card the bar widget opens: a bar for each part and a line of details.
// `w` is the widget, for its readings, colors and strings.
Column {
  id: card
  property var w
  spacing: Style.space(14)

  component PlainText: Text {
    textFormat: Text.PlainText
    color: Commons.Color.popups.text
    font.family: Style.font.family
    font.pixelSize: Style.font.body
    elide: Text.ElideRight
  }

  // One part of the machine: its name and use, a bar, and a line of details.
  component Part: Column {
    id: part
    property string title
    property color tint
    property real fraction: 0
    property string value
    property var details: []   // [{ text, color }]
    width: parent ? parent.width : 0
    spacing: Style.space(5)

    Item {
      width: parent.width
      height: titleText.implicitHeight
      PlainText {
        id: titleText
        anchors.left: parent.left
        width: parent.width - valueText.implicitWidth - Style.space(8)
        text: part.title
        color: part.tint
        font.bold: true
      }
      PlainText { id: valueText; anchors.right: parent.right; text: part.value }
    }
    Rectangle {
      width: parent.width
      height: Style.space(6)
      radius: height / 2
      color: Qt.rgba(Commons.Color.popups.text.r, Commons.Color.popups.text.g, Commons.Color.popups.text.b, 0.12)
      Rectangle {
        width: parent.width * Math.max(0, Math.min(1, part.fraction))
        height: parent.height
        radius: parent.radius
        color: part.tint
        Behavior on width { NumberAnimation { duration: Style.duration(250); easing.type: Easing.OutCubic } }
      }
    }
    Row {
      spacing: Style.space(14)
      Repeater {
        model: part.details
        PlainText {
          required property var modelData
          visible: modelData.text !== ""
          text: modelData.text
          color: modelData.color || Commons.Color.popups.text
          opacity: modelData.color ? 1 : 0.75
          font.pixelSize: Style.font.bodySmall
        }
      }
    }
  }



  Item {
    width: parent.width
    height: Math.max(heading.implicitHeight, openButton.implicitHeight)
    PlainText {
      id: heading
      anchors.verticalCenter: parent.verticalCenter
      text: w.tr("title")
      font.pixelSize: Style.font.subtitle
      font.bold: true
    }
    Button {
      id: openButton
      anchors.right: parent.right
      anchors.verticalCenter: parent.verticalCenter
      iconText: "󰏌"
      text: w.tr("open")
      bordered: true
      foreground: Commons.Color.popups.text
      onClicked: w.openRig()
    }
  }

  PlainText {
    visible: !w.reading
    width: parent.width
    wrapMode: Text.WordWrap
    text: w.failed ? w.tr("missing") : w.tr("loading")
    opacity: 0.75
  }

  Part {
    visible: !!w.cpu
    title: w.tr("processor")
    tint: w.cpuColor
    fraction: w.cpu && w.cpu.usage !== null ? w.cpu.usage / 100 : 0
    value: w.pct(w.cpu ? w.cpu.usage : null)
    details: w.cpu ? [
      { text: w.cpu.clock !== null ? w.fmt(w.cpu.clock / 1000, 1) + " GHz" : "" },
      { text: w.temp(w.cpu.temp), color: w.cpu.temp >= 75 ? w.heat(w.cpu.temp) : undefined }
    ] : []
  }

  Part {
    visible: !!w.mem
    title: w.tr("memory")
    tint: w.memColor
    fraction: w.mem && w.mem.load !== null ? w.mem.load / 100 : 0
    value: w.pct(w.mem ? w.mem.load : null)
    details: w.mem ? [
      { text: w.mem.used !== null && w.mem.available !== null
          ? w.tr("usedOf").arg(w.fmt(w.mem.used, 1)).arg(w.fmt(w.mem.used + w.mem.available, 1)) : "" },
      { text: w.mem.swap !== null ? w.tr("swap").arg(w.fmt(w.mem.swap, 1)) : "" }
    ] : []
  }

  Part {
    visible: !!w.reading
    title: w.gpu ? Report.shortGpuName(w.gpu.name) : w.tr("graphics")
    tint: w.gpuColor
    fraction: w.gpu && w.gpu.load !== null ? w.gpu.load / 100 : 0
    value: w.gpuText
    details: !w.gpu ? [{ text: w.tr("noGpu") }] : [
      { text: w.temp(w.gpu.temp), color: w.gpu.temp >= 75 ? w.heat(w.gpu.temp) : undefined },
      { text: w.gpu.vram !== null ? w.tr("vram").arg(w.fmt(w.gpu.vram, 0)) : "" },
      { text: w.gpu.clock !== null ? w.fmt(w.gpu.clock, 0) + " MHz" : "" }
    ]
  }

  PanelSeparator { foreground: Commons.Color.popups.text }

  PlainText {
    width: parent.width
    text: w.tr("footer").arg(w.every)
    font.pixelSize: Style.font.caption
    opacity: 0.6
  }
}
