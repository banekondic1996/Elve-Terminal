#!/bin/sh
# Installs the AppImage for the current user (no root needed).
#   ./install.sh               install
#   ./install.sh --uninstall   remove (settings and history are kept)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
target=$HOME/.local/bin/elve-terminal
desktop=$data/applications/elve-terminal.desktop
icons=$data/icons/hicolor

refresh() {
    update-desktop-database "$data/applications" 2>/dev/null || true
    gtk-update-icon-cache -q -t "$icons" 2>/dev/null || true
    kbuildsycoca6 2>/dev/null || kbuildsycoca5 2>/dev/null || true
}

if [ "${1:-}" = "--uninstall" ]; then
    rm -f "$target" "$desktop"
    for size in 16 32 48 64 128 256 512; do
        rm -f "$icons/${size}x${size}/apps/elve-terminal.png"
    done
    refresh
    echo "Elve Terminal removed."
    exit 0
fi

image=$here/Elve_Terminal-x86_64.AppImage
[ -f "$image" ] || { echo "Put install.sh next to Elve_Terminal-x86_64.AppImage" >&2; exit 1; }

mkdir -p "$HOME/.local/bin" "$data/applications"
# Remove the app under its other name (its settings are imported on first start).
rm -f "$HOME/.local/bin/banana-terminal" "$data/applications/banana-terminal.desktop"
for size in 16 32 48 64 128 256 512; do
    rm -f "$icons/${size}x${size}/apps/banana-terminal.png"
done
install -m 755 "$image" "$target"

tmp=$(mktemp -d)
(cd "$tmp" && "$target" --appimage-extract 'usr/share/icons/*' >/dev/null)
mkdir -p "$icons"
cp -r "$tmp/squashfs-root/usr/share/icons/hicolor/." "$icons/"
rm -rf "${tmp:?}"

cat > "$desktop" <<DESKTOP
[Desktop Entry]
Type=Application
Name=Elve Terminal
Comment=Terminal with clickable command history
Exec="$target"
Icon=elve-terminal
Terminal=false
X-TerminalArgDir=--working-directory=
Categories=System;TerminalEmulator;
StartupWMClass=elve-terminal
DESKTOP
refresh
echo "Installed. Find 'Elve Terminal' in your app menu, or run: $target"
