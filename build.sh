#!/bin/sh
# Cross-build librmpp-format.so. SDK defaults to ../sdk (Arm GNU aarch64 + Qt 6.10 headers + device libs).
#   ./build.sh                 the add-on (release build)
#   DEV=1 ./build.sh           the add-on with the development probe loader (see docs/install.md)
#   ./build.sh probes/NAME.cpp a development probe (build/NAME.so)
set -e
cd "$(dirname "$0")"
SDK=${SDK:-../sdk}
CXX=${CXX:-$SDK/bin/aarch64-none-linux-gnu-g++}
Q=$SDK/qt/usr/include/qt6
mkdir -p build
SRC=${1:-src/rmppformat.cpp}
OUT=build/librmpp-format.so
[ -n "$1" ] && OUT=build/$(basename "$1" .cpp).so
DEFS=
[ -n "$DEV" ] && [ -z "$1" ] && DEFS=-DRMPP_FORMAT_DEV
"$CXX" -std=c++17 -O2 -fPIC -shared -DQT_NO_VERSION_TAGGING -DQT_NO_DEBUG $DEFS \
  -I"$Q" -I"$Q/QtCore" -I"$Q/QtGui" -I"$Q/QtQml" -I"$Q/QtQuick" \
  "$SRC" -o "$OUT" -L"$SDK/devlibs" \
  -l:libQt6Core.so.6 -l:libQt6Gui.so.6 -l:libQt6Qml.so.6 -l:libQt6Quick.so.6 -ldl \
  -Wl,--allow-shlib-undefined -Wl,-soname,$(basename "$OUT")
ls -la "$OUT"
