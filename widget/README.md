# Rig's bar widget

An [Omarchy](https://omarchy.org) bar widget that shows CPU, memory and GPU use from `rig report --json`, with a card of clocks, temperatures and memory. See [the Rig README](../README.md#bar-widget) for what it shows and how to install it.

```bash
node tests/report.test.js     # the parser, including a sleeping GPU and bad input
tests/screenshot.sh           # redraws ../docs/widget-bar.png and ../docs/widget-card.png
omarchy plugin validate .
```

`tests/screenshot.sh` opens a floating window for a few seconds, so the display has to be on.
