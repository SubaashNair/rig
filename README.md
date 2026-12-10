# Rig

![Rig's sensors, a card per part of the machine](docs/screenshot.png)

What's in your machine, how hot, fast and busy it is, and what's keeping it busy. Rig is a system monitor for [Omarchy](https://omarchy.org) in the spirit of HWiNFO and btop together:

- **Summary**: the processor, board, memory, graphics, storage and battery.
- **Sensors**: a card per part of the machine, with a tile for every temperature, clock, load, fan and voltage, each drive's reads and writes, and each network card's traffic, with current, lowest, highest and average.
- **Graphs**: a ring for every temperature and every drive's and card's traffic, with the last 1 to 30 minutes drawn in cells behind it.
- **Processes**: a card for each kind of process (the apps you opened, what runs in your terminals, your background services, the desktop and the system), with its share of the memory, its CPU and its biggest apps or services; click one to narrow the list to it. Then what's running, its CPU and memory in green, yellow or red as the use is light, moderate or heavy, sorted by CPU, memory, name, ID or user, filtered as you type, and ended after a confirmation.

![Rig's processes, summed up by kind in cards above the list](docs/processes.png)

Everything comes from sysfs and procfs, so it needs no root and no daemon. Ending a process checks that its ID still belongs to the process you picked, so a program that started since under a reused ID is never ended by mistake; processes of other users and the system can't be ended from it. NVIDIA GPUs are read with `nvidia-smi`, but only while they're awake: a GPU that's runtime-suspended shows as asleep, and Rig doesn't wake it to read it. A reading the kernel keeps root-only, such as RAPL package power, is shown as that, not left out.

It samples every second while the window is in front and every five seconds behind other windows, so the highest temperature still catches the game or build that ran in the meantime. It follows the Omarchy theme and language live.

## Keys

| Key | Action |
| --- | --- |
| `1` | Show the summary |
| `2` | Show the sensors |
| `3` | Show the graphs |
| `4` | Show the processes |
| `Tab` | Switch between them |
| `-` `+` | Show more or less time in the graphs |
| `Space` | Pause or resume the readings |
| `R` | Reset lowest, highest and average |
| `↑` `↓` `PgUp` `PgDn` `Home` `End` | Scroll, or move through the processes |
| `/` | Filter the processes (`Esc` clears) |
| `C` `M` `N` `P` `U` | Sort processes by CPU, memory, name, ID or user |
| `K` or `Del` | End the selected process, after asking |
| `Esc` | Step back out of a kind of process picked on its card |
| `?` | Show or hide the shortcuts |
| `Q` | Quit |

## Command line

```sh
rig report          # the summary and one reading of every sensor
rig report --json   # the same, as JSON
```

## Build

```sh
bin/build
bin/test
cmake --install build --prefix ~/.local   # appears in the app launcher
```

To draw the icon in the Omarchy theme's colors, as Omarchy's own apps are, add it to the papercraft and arcade icon sets and redraw the icons in the set you use:

```bash
for set in papercraft arcade; do
  mkdir -p ~/.config/omarchy/icons/$set
  cp share/icons/$set/rig.svg.tpl ~/.config/omarchy/icons/$set/
done
rm -f ~/.local/share/icons/hicolor/scalable/apps/rig.svg   # only if installed with cmake before
omarchy icons set "$(omarchy-icons-current --id)"
```

The picture of the processes is of a made-up machine, drawn by a test:

```bash
RIG_README_SCREENSHOT=$PWD/docs/processes.png QT_QPA_PLATFORM=offscreen build/rig_tests readmeScreenshotOfTheProcesses
```

Requires Qt 6 (base, declarative, svg, wayland) and CMake. `nvidia-utils` is optional, for NVIDIA GPUs.
