#!/bin/bash
set -e

ROOT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
DIST_DIR="$ROOT_DIR/dist"
CORES="$(nproc --all)"

if [[ -n "$1" ]]; then
    DIST_DIR="$1"
fi

echo "DIST_DIR: $DIST_DIR"
echo "CORES: $CORES"

echo "*** plugin ***"
pushd "$ROOT_DIR/plugin"
make -j$CORES
popd > /dev/null

mkdir -p "$DIST_DIR/kaihen/plugins/Ounce-clk"
cp -vf "$ROOT_DIR/plugin/out/Ounce-clk.nso" "$DIST_DIR/kaihen/plugins/Ounce-clk/Ounce-clk.nso"
cp -vf "$ROOT_DIR/plugin/toolbox.json" "$DIST_DIR/kaihen/plugins/Ounce-clk/toolbox.json"

echo "*** overlay ***"
pushd "$ROOT_DIR/overlay"
make -j$CORES
popd > /dev/null

mkdir -p "$DIST_DIR/switch/.overlays"
cp -vf "$ROOT_DIR/overlay/out/Ounce-clk.ovl" "$DIST_DIR/switch/.overlays/Ounce-clk.ovl"

echo "*** assets ***"
mkdir -p "$DIST_DIR/config/Ounce-clk"
cp -vf "$ROOT_DIR/config.ini.template" "$DIST_DIR/config/Ounce-clk/config.ini.template"
