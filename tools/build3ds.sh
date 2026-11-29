#!/bin/bash
# The 3DS build (after tools/setup.py): w311.3dsx and its files, laid out for the SD card
# in 3ds-sd/ (copy what is in it to the card's root: 3ds/w311.3dsx, 3ds/win311/).
# devkitARM: $DEVKITPRO if it is set, else the devkitpro/devkitarm Docker image.
#   bash tools/build3ds.sh [PCRECOMP]
set -e
cd "$(dirname "$0")/.."
REPO=$PWD
PCR=$(cd "${1:-${PCRECOMP:-../pcrecomp-w311}}" && pwd)
if [ -z "$DEVKITPRO" ] && [ -z "$W311_IN_DOCKER" ]; then
  command -v docker >/dev/null || { echo "Setup stopped: the 3DS build needs Docker (running) or devkitPro (DEVKITPRO set)." >&2; exit 1; }
  # the repo and pcrecomp, each mounted where the other expects it
  exec docker run --rm -e W311_IN_DOCKER=1 -v "$REPO:/w/repo" -v "$PCR:/w/pcrecomp" -w /w/repo \
    devkitpro/devkitarm bash tools/build3ds.sh /w/pcrecomp
fi
cmake -S . -B build-3ds -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" -DCMAKE_BUILD_TYPE=Release \
  -DPCRECOMP="$PCR" -DW16="$REPO/work/w16" >/dev/null
cmake --build build-3ds -j "$(nproc)"
D=3ds-sd/3ds/win311
mkdir -p "$D/sys"
cp build-3ds/w311.3dsx 3ds-sd/3ds/
cp -r work/root "$D/"
cp work/w311/sys/KRNL386.EXE work/w311/sys/VGA.DRV "$D/sys/"
cp work/w16/mem_image.bin "$D/"
echo "3DS: copy what is in 3ds-sd/ to your SD card's root, then start w311 from the Homebrew Launcher."
