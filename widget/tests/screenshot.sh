#!/bin/bash
# Draws the bar item and its card, with live readings and the current theme,
# into the repository's docs/widget-bar.png and docs/widget-card.png. Needs the display on: it opens a
# floating window for a few seconds, without taking focus.
set -uo pipefail
plugin=$(realpath "$(dirname "$0")/..")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/config"
for item in "$OMARCHY_PATH"/shell/*; do
  [[ $(basename "$item") == "shell.qml" ]] || ln -s "$item" "$work/config/$(basename "$item")"
done

cat > "$work/config/shell.qml" <<EOF
import QtQuick
import Quickshell
import qs.Commons
import qs.Commons as Commons

ShellRoot {
  id: root
  property var widget
  property int step: 0

  FloatingWindow {
    implicitWidth: 720
    implicitHeight: 520
    color: Commons.Color.background

    Rectangle {
      id: barStrip
      x: 20; y: 20
      width: root.widget ? root.widget.width + 48 : 300
      height: Style.bar.sizeHorizontal + 8
      color: Commons.Color.bar.background
      Item { id: host; anchors.centerIn: parent; width: parent.width - 16; height: Style.bar.sizeHorizontal }
    }

    Rectangle {
      id: cardFrame
      x: 20; y: 80
      width: Style.space(340) + Style.spacing.popupPadding * 2 + 4
      height: (cardHost.item ? cardHost.item.implicitHeight : 0) + Style.spacing.popupPadding * 2 + 4
      color: Commons.Color.popups.background
      border.color: Commons.Color.popups.border
      border.width: Math.max(1, Style.space(2))
      radius: Style.space(8)
      Loader {
        id: cardHost
        x: Style.spacing.popupPadding + 2; y: Style.spacing.popupPadding + 2
        width: Style.space(340)
        active: false
        source: "file://$plugin/Card.qml"
        onLoaded: { item.w = root.widget; item.width = width }
      }
    }
  }

  Timer {
    interval: 1500
    repeat: true
    running: true
    onTriggered: {
      if (root.step === 0) {
        var c = Qt.createComponent("file://$plugin/BarWidget.qml")
        if (c.status !== Component.Ready) { console.log("SHOT_ERROR " + c.errorString()); Qt.quit(); return }
        root.widget = c.createObject(host, { moduleName: "screenshot", height: Style.bar.sizeHorizontal })
        root.widget.anchors.verticalCenter = host.verticalCenter
        root.widget.anchors.right = host.right
      } else if (root.step === 1) {
        cardHost.active = true
      } else if (root.step === 3) {
        barStrip.grabToImage(function(r) {
          r.saveToFile("$work/bar.png")
          cardFrame.grabToImage(function(r2) { r2.saveToFile("$work/card.png"); console.log("SHOT_SAVED"); Qt.quit() })
        })
      }
      root.step++
    }
  }
}
EOF

command="export HOME=${HOME@Q} OMARCHY_PATH=${OMARCHY_PATH@Q} QT_QPA_PLATFORMTHEME= QT_STYLE_OVERRIDE=; exec timeout 25 quickshell -p ${work@Q}/config --no-color >${work@Q}/log 2>&1"
hyprctl dispatch "hl.dsp.exec_cmd($(jq -Rn --arg c "bash -c ${command@Q}" '$c'), { float = true, no_initial_focus = true })" >/dev/null
for _ in {1..60}; do
  grep -qE "SHOT_SAVED|SHOT_ERROR" "$work/log" 2>/dev/null && break
  sleep 0.5
done
sleep 0.5
pgrep -f -- "quickshell -p $work/config" | xargs -r kill 2>/dev/null
grep -E "SHOT_ERROR|WARN|ERROR" "$work/log" | grep -v qmlscanner | head -20
[[ -s $work/card.png ]] || { echo "nothing was drawn" >&2; exit 1; }
docs="$plugin/../docs"
magick "$work/bar.png" -resize 200% "$docs/widget-bar.png"
magick "$work/card.png" -resize 200% "$docs/widget-card.png"
echo "wrote docs/widget-bar.png and docs/widget-card.png"
