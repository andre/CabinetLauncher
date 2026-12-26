#!/usr/bin/env bash
# Build, test and install the launcher for this user. Does not restart it
# (`cabinetctl restart`) and does not edit the main sway config.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"

cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
# The runtime is the directory above this one. Nothing installed refers back to
# the source. An existing launcher.conf and images are left as they are.
runtime="$(dirname "$PWD")"
install -m755 build/CabinetLauncher "$runtime/CabinetLauncher"
[[ -e "$runtime/launcher.conf" ]] || install -m644 launcher.conf "$runtime/launcher.conf"
mkdir -p "$runtime/images"

install -D -m755 bin/cabinetctl "$HOME/.local/bin/cabinetctl"
install -D -m644 system/cabinet-launcher.service "$HOME/.config/systemd/user/cabinet-launcher.service"
install -D -m644 system/80-cabinet-launcher.conf "$HOME/.config/sway/config.d/80-cabinet-launcher.conf"
rm -rf "$HOME/.local/share/icons/blank"
mkdir -p "$HOME/.local/share/icons"
cp -a cursor-theme/blank "$HOME/.local/share/icons/blank"
# Needs root; takes effect from the next boot
sudo install -Dm644 system/user-nice.conf "/etc/systemd/system/user@$(id -u).service.d/cabinet-nice.conf"
sudo systemctl daemon-reload
systemctl --user daemon-reload
