# Rig's bar widget

An [Omarchy](https://omarchy.org) bar widget that shows CPU, memory and GPU use from `rig report --json`, with a card of clocks, temperatures and memory. It's installed with Rig, to `share/rig/widget`, and Rig links it into `~/.config/omarchy/plugins` the first time it opens (`src/widgetsetup.h`). See [the Rig README](../README.md#bar-widget) for what it shows.

```bash
node tests/report.test.js     # the parser, including a sleeping GPU and bad input
tests/screenshot.sh           # redraws ../docs/widget-bar.png and ../docs/widget-card.png
omarchy plugin validate .
```

`tests/screenshot.sh` opens a floating window for a few seconds, so the display has to be on.
