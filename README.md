# Rig

![Rig's sensors table](docs/screenshot.png)

What's in your machine, and how hot, fast and busy it is right now. Rig is a hardware monitor for [Omarchy](https://omarchy.org) in the spirit of HWiNFO: a summary of the processor, board, memory, graphics, storage and battery, one table of every sensor with its current, lowest, highest and average value, and a graph of every temperature over the last 1 to 30 minutes.

Everything comes from sysfs and procfs, so it needs no root and no daemon. NVIDIA GPUs are read with `nvidia-smi`, but only while they're awake: a GPU that's runtime-suspended shows as asleep, and Rig doesn't wake it to read it. A reading the kernel keeps root-only, such as RAPL package power, is shown as that, not left out.

It samples every second while the window is in front and every five seconds behind other windows, so the highest temperature still catches the game or build that ran in the meantime. It follows the Omarchy theme and language live.

## Keys

| Key | Action |
| --- | --- |
| `1` | Show the summary |
| `2` | Show the sensors |
| `3` | Show the temperature graphs |
| `Tab` | Switch between them |
| `-` `+` | Show more or less time in the graphs |
| `Space` | Pause or resume the readings |
| `R` | Reset lowest, highest and average |
| `↑` `↓` `PgUp` `PgDn` `Home` `End` | Scroll |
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

Requires Qt 6 (base, declarative, svg, wayland) and CMake. `nvidia-utils` is optional, for NVIDIA GPUs.
