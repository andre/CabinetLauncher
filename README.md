# CabinetLauncher

Coordinates the arcade cabinet. It starts RetroFE, shows ambient images when RetroFE exits,
and starts it again on a panel button. See `PLAN.md`.

## Build and test

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Needs SDL3, OpenGL ES (Mesa) and CMake, all already on the cabinet.

## Where things are

`~/CabinetLauncher/` is what runs: the program, `launcher.conf` (edit this one), `images/`,
and `dev/` (this source). `dev/launcher.conf` is only the starting copy for a new install.
The paths below are relative to `dev/`. Images are not part of the source.

## Install and run

```sh
./install.sh         # in dev/: build, test, install
cabinetctl restart
```

At boot, sway (`system/80-cabinet-launcher.conf`) starts it as the systemd user service
`cabinet-launcher.service`. Control it with `cabinetctl {stop|start|restart|launch|status|logs}`,
or from a keyboard: Super+Shift+M stops it for maintenance, Super+Shift+R starts it.

- The exit combo quits RetroFE (`controllerComboExitAction=QUIT`) and ambient mode appears.
- In ambient mode, stick left or right changes the image and any panel button starts RetroFE.
- Button LEDs (through `coinops-led`) glow as soon as ambient mode starts, and after
  `attractModeTime` without input in the RetroFE menu.

Settings are in `../launcher.conf`. Going back to the old startup is described in `~/readme.txt`.

## Layout

| File | What |
|---|---|
| `src/main.cpp` | Switches between RetroFE and ambient mode |
| `src/ambient.*` | The ambient windows: rotation and fades |
| `src/target.*` | Starts and stops RetroFE |
| `src/sway.*` | Asks sway whether RetroFE's windows exist |
| `src/config.*` | Reads `launcher.conf` |
| `src/renderer.*` | A fullscreen window per monitor, drawn with OpenGL ES 3 |
| `src/playlist.*` | Image order and marquee pairing |
| `src/panel.*` | Control panel input from evdev |
| `src/activity.*` | Notices input on any device, for the idle glow |
| `src/leds.*` | Runs `coinops-led` and decides when the menu is idle |
| `third_party/stb_image.h` | PNG and JPEG loading (public domain) |
| `cursor-theme/blank/` | Invisible pointer |
| `system/` | systemd unit, sway config, and the priority drop-in |
| `bin/cabinetctl` | Control command |
