#!/bin/sh
# Builds Elve_Terminal-x86_64.AppImage.
#   QTERMWIDGET=/prefix    a QTermWidget built with the data-directory patch
#   LINUXDEPLOY=/path      linuxdeploy (with linuxdeploy-plugin-qt beside it)
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$PWD}
work=$(mktemp -d)
app=$work/AppDir

cmake -S "$src" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
      -DCMAKE_PREFIX_PATH="$QTERMWIDGET" -DBUILD_TESTING=OFF
cmake --build "$work/build" -j"$(nproc)"
DESTDIR=$app cmake --install "$work/build"

mkdir -p "$app/usr/share/qtermwidget5" "$app/usr/share/elve-terminal/fonts"
cp -r "$QTERMWIDGET/share/qtermwidget5/color-schemes" "$QTERMWIDGET/share/qtermwidget5/kb-layouts" \
      "$app/usr/share/qtermwidget5/"
cp /usr/share/fonts/truetype/inconsolata/Inconsolata.otf "$app/usr/share/elve-terminal/fonts/"

# Native Wayland support; background blur does not work through XWayland.
export EXTRA_PLATFORM_PLUGINS="libqwayland-generic.so;libqwayland-egl.so"
export EXTRA_QT_PLUGINS="wayland-shell-integration;wayland-decoration-client;wayland-graphics-integration-client"

cd "$out"
LD_LIBRARY_PATH="$QTERMWIDGET/lib" OUTPUT=Elve_Terminal-x86_64.AppImage APPIMAGE_EXTRACT_AND_RUN=1 \
    "$LINUXDEPLOY" --appdir "$app" --plugin qt --output appimage \
    -d "$app/usr/share/applications/elve-terminal.desktop" \
    -i "$app/usr/share/icons/hicolor/256x256/apps/elve-terminal.png"
rm -rf "${work:?}"
