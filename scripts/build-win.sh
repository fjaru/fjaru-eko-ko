#!/usr/bin/env bash
# Build the plugin on Windows (MSVC) from WSL.
#
# The repo lives on the WSL filesystem; MSVC is unreliable on \\wsl$ paths, so the
# source tree is mirrored to a Windows directory and built there with the CMake +
# Ninja bundled with Visual Studio Build Tools 2022.
#
# After a successful build, the .vst3 bundle is copied into the system VST3 folder.
#
# Usage: scripts/build-win.sh [Debug|Release] [--no-install]   (default: Release)
# Env:   FJARU_WIN_DIR     Windows-side mirror (default: /mnt/c/dev/fjaru-eko-ko)
#        FJARU_VST3_DIR    install target (default: C:\Program Files\Common Files\VST3)

set -euo pipefail

CONFIG=Release
INSTALL=1
for arg in "$@"; do
    case "$arg" in
        Debug|Release) CONFIG="$arg" ;;
        --no-install)  INSTALL=0 ;;
        *) echo "Unknown argument: $arg" >&2; exit 2 ;;
    esac
done
REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WIN_DIR="${FJARU_WIN_DIR:-/mnt/c/dev/fjaru-eko-ko}"
VST3_DIR="${FJARU_VST3_DIR:-/mnt/c/Program Files/Common Files/VST3}"
VS_DIR='C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools'
CMAKE_EXE="$VS_DIR\\Common7\\IDE\\CommonExtensions\\Microsoft\\CMake\\CMake\\bin\\cmake.exe"
BUILD_SUBDIR="build-win-${CONFIG,,}"

mkdir -p "$WIN_DIR"
echo ">> Mirroring source to $WIN_DIR"
rsync -a --delete \
    --exclude '.git' --exclude 'build/' --exclude 'build-*/' --exclude 'cmake-build-*/' \
    --exclude '*:Zone.Identifier' \
    "$REPO_DIR/" "$WIN_DIR/"
# The fjaru-ui kit sits next to the plugin (CMake: FJARU_UI_DIR = ../fjaru-ui): mirror it too.
KIT_DIR="$(cd "$REPO_DIR/../fjaru-ui" && pwd)"
echo ">> Mirroring the fjaru-ui kit to $(dirname "$WIN_DIR")/fjaru-ui"
rsync -a --delete --exclude '.git' --exclude '*:Zone.Identifier' "$KIT_DIR/" "$(dirname "$WIN_DIR")/fjaru-ui/"

WIN_DIR_W="$(wslpath -w "$WIN_DIR")"

# vcvars64 sets up cl.exe/link.exe and puts the bundled ninja on PATH.
BAT="$WIN_DIR/.build-win.bat"
cat > "$BAT" <<BAT
@echo off
call "$VS_DIR\\VC\\Auxiliary\\Build\\vcvars64.bat" >nul || exit /b 1
cd /d "$WIN_DIR_W" || exit /b 1
"$CMAKE_EXE" -S . -B $BUILD_SUBDIR -G Ninja -DCMAKE_BUILD_TYPE=$CONFIG || exit /b 1
"$CMAKE_EXE" --build $BUILD_SUBDIR --parallel || exit /b 1
BAT
sed -i 's/$/\r/' "$BAT"

echo ">> Building ($CONFIG) with MSVC"
(cd /mnt/c && cmd.exe /c "$(wslpath -w "$BAT")")

ARTEFACTS="$WIN_DIR/$BUILD_SUBDIR/EkoKo_artefacts/$CONFIG"
echo ">> Done:"
echo "   VST3:       $(wslpath -w "$ARTEFACTS/VST3/fjaru-eko-ko.vst3")"
echo "   Standalone: $(wslpath -w "$ARTEFACTS/Standalone/fjaru-eko-ko.exe")"

if [[ $INSTALL -eq 1 ]]; then
    echo ">> Installing to $(wslpath -w "$VST3_DIR")"
    # Replace an old single-file (bare DLL) install with the bundle folder.
    if [[ -f "$VST3_DIR/fjaru-eko-ko.vst3" ]]; then
        rm "$VST3_DIR/fjaru-eko-ko.vst3" || { echo "!! Could not remove old $VST3_DIR/fjaru-eko-ko.vst3 (loaded in a host?)" >&2; exit 1; }
    fi
    # Fails if a host currently has the plugin loaded (Windows locks the DLL).
    if rsync -a --delete "$ARTEFACTS/VST3/fjaru-eko-ko.vst3/" "$VST3_DIR/fjaru-eko-ko.vst3/"; then
        echo "   Installed $(wslpath -w "$VST3_DIR/fjaru-eko-ko.vst3")"
    else
        echo "!! Install failed. Is the plugin loaded in a host? Close it (or remove it from the session) and rerun." >&2
        exit 1
    fi
fi
