#!/bin/sh
# Pack a staged CMake install prefix including its release runtime and notices.
set -eu
if [ "$#" -ne 4 ]; then
    echo "Usage: $0 PREFIX APPIMAGETOOL RUNTIME-X86_64 OUTPUT.AppImage" >&2
    exit 2
fi
prefix=$(realpath "$1")
tool=$(realpath "$2")
runtime=$(realpath "$3")
output=$(realpath -m "$4")
here=$(dirname "$(realpath "$0")")
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
appdir=$stage/OpenTourist3.AppDir
mkdir -p "$appdir/usr" "$(dirname "$output")"
cp -a "$prefix/." "$appdir/usr/"
install -m 755 "$here/opentourist3" "$appdir/usr/bin/"
ln -s usr/bin/opentourist3 "$appdir/AppRun"
install -Dm 644 "$here/opentourist3.desktop" "$appdir/usr/share/applications/opentourist3.desktop"
ln -s usr/share/applications/opentourist3.desktop "$appdir/opentourist3.desktop"
icon=usr/share/icons/hicolor/256x256/apps/opentourist3.png
mkdir -p "$(dirname "$appdir/$icon")"
magick "$here/../../logo.png" -resize 256x256 "$appdir/$icon"
ln -s "$icon" "$appdir/opentourist3.png"
ln -s opentourist3.png "$appdir/.DirIcon"
ARCH=x86_64 "$tool" --runtime-file "$runtime" "$appdir" "$output"
