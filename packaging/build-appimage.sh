#!/bin/sh
# Builds Elve_Terminal-x86_64.AppImage.
#   QTERMWIDGET=/prefix    a QTermWidget built with the data-directory patch
#   LINUXDEPLOY=/path      linuxdeploy (with linuxdeploy-plugin-qt beside it)
#   APPIMAGETOOL=/path     appimagetool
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
export APPIMAGE_EXTRACT_AND_RUN=1
LD_LIBRARY_PATH="$QTERMWIDGET/lib" "$LINUXDEPLOY" --appdir "$app" --plugin qt \
    -d "$app/usr/share/applications/elve-terminal.desktop" \
    -i "$app/usr/share/icons/hicolor/256x256/apps/elve-terminal.png"

# linuxdeploy's launcher starts the program as "AppRun.wrapped", which is the name
# system monitors then show. Start the real binary instead.
rm -f "$app/AppRun" "$app/AppRun.wrapped"
cat > "$app/AppRun" <<'APPRUN'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
export APPDIR="${APPDIR:-$here}"
for hook in "$here"/apprun-hooks/*.sh; do
    [ -f "$hook" ] && . "$hook"
done
exec "$here/usr/bin/elve-terminal" "$@"
APPRUN
chmod +x "$app/AppRun"
ARCH=x86_64 "$APPIMAGETOOL" "$app" Elve_Terminal-x86_64.AppImage
rm -rf "${work:?}"
