#!/usr/bin/env bash
# Builds the plugin. The result lies in $WORK/build/VST3/Release.
#   ./build.sh            build and install for this user (Linux)
#   ./build.sh release    build a version that runs on other computers, do not install it (Linux, Windows with Git Bash)
#
# Linux needs: sudo apt install build-essential cmake git pkg-config libx11-dev libxcb1-dev libxcb-util-dev
#   libxcb-cursor-dev libxcb-keysyms1-dev libxcb-xkb-dev libxcb-render-util0-dev libxcb-image0-dev libxkbcommon-dev
#   libxkbcommon-x11-dev libcairo2-dev libpango1.0-dev libfontconfig-dev libfreetype-dev libexpat1-dev libglib2.0-dev
#   libwayland-dev wayland-protocols
# Windows needs: Visual Studio 2022 with C++, CMake, Git
set -euo pipefail
src="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
name=PolyGlide-DreamSynth
work="${WORK:-$HOME/.cache/dreamsynth-fork}"
work="${work//\\//}"        # CMake does not like backslashes
sdk="${VST3_SDK_DIR:-$work/vst3sdk}"
commit=3cdf9ca        # VST3 SDK 3.8.1
mkdir -p "$work"

if [[ ! -d "$sdk" ]]; then
    rm -rf "$sdk.new"
    git clone -q -c core.autocrlf=false https://github.com/steinbergmedia/vst3sdk.git "$sdk.new"
    git -C "$sdk.new" checkout -q "$commit"
    git -C "$sdk.new" -c core.autocrlf=false submodule update -q --init --recursive --depth 1 base cmake pluginterfaces public.sdk vstgui4
    patch -d "$sdk.new" -p1 < "$src/patches/vst3sdk-3.8.1.patch"
    mv "$sdk.new" "$sdk"
fi

portable=OFF; [[ "${1:-}" == release && "$(uname -s)" == Linux ]] && portable=ON
cmake -S "$src" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DVST3_SDK_DIR="$sdk" -DPORTABLE=$portable ${CMAKE_ARGS:-}
cmake --build "$work/build" --config Release --parallel --target $name ${EXTRA_TARGETS:-}

if [[ "${1:-}" != release ]]; then
    mkdir -p "$HOME/.vst3"
    rm -rf "$HOME/.vst3/$name.vst3"
    cp -r "$work/build/VST3/Release/$name.vst3" "$HOME/.vst3/"
    echo "Installed: $HOME/.vst3/$name.vst3"
fi
