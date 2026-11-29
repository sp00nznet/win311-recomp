#!/bin/bash
# Linux setup (Windows: Setup.cmd). From your own Windows 3.11 disks to a recompiled
# Windows 3.11, built only for the targets you ask for:
#   pc   this computer: a 32-bit Linux build in an SDL2 window
#   3ds  a New 3DS (.3dsx + its files for the SD card), built in Docker or with devkitPro
#
#   ./setup.sh DIR                         # the folder with your disk images (or a .zip/.7z of them)
#   ./setup.sh --targets pc,3ds DIR
#   ./setup.sh --yes --game-dir DIR --targets 3ds   # as the recomp launcher runs it
#   ./setup.sh --force ...                  # lift again even if work/w16 is there
set -e
cd "$(dirname "$0")"
ROOT=$PWD
GAME=; TARGETS=pc; FORCE=
while [ $# -gt 0 ]; do
  case $1 in
    --yes) ;;                                   # nothing here asks
    --force) FORCE=1 ;;
    --game-dir) GAME=$2; shift ;;
    --targets) TARGETS=${2:-pc}; shift ;;
    *) GAME=$1 ;;
  esac
  shift
done
case ",$TARGETS," in *,linux,*) TARGETS="$TARGETS,pc" ;; esac
want() { case ",$TARGETS," in *,$1,*) return 0 ;; esac; return 1; }
say()  { printf '%s\n' "$*"; }
step() { printf '\n\033[36m[%s/%s] %s\033[0m\n' "$1" "$N" "$2"; }
fail() { printf '\n\033[31mSetup stopped: %s\033[0m\n' "$*" >&2; exit 1; }
N=3; want pc && N=$((N + 1)); want 3ds && N=$((N + 1))
want pc || want 3ds || fail "no target: --targets pc, 3ds or pc,3ds"
PCR=${PCRECOMP:-$ROOT/../pcrecomp-w311}

# ---- 1. tools -------------------------------------------------------------------
step 1 "Checking the tools"
need=()
[ -f "$PCR/runtime/win16/identity/host.c" ] || command -v git >/dev/null || need+=(git)
for t in python3; do command -v $t >/dev/null || need+=("$t"); done
if want pc; then
  for t in cc cmake pkg-config; do command -v $t >/dev/null || need+=("$t"); done
  export PKG_CONFIG_LIBDIR=/usr/lib/i386-linux-gnu/pkgconfig:/usr/lib32/pkgconfig:/usr/lib/pkgconfig:/usr/share/pkgconfig
  echo 'int main(void){return 0;}' > /tmp/w311m32.c
  cc -m32 /tmp/w311m32.c -o /tmp/w311m32 2>/dev/null || need+=("32-bit gcc (gcc-multilib)")
  pkg-config --exists sdl2 2>/dev/null || need+=("SDL2 for i386")
fi
if want 3ds && [ -z "$DEVKITPRO" ]; then
  docker info >/dev/null 2>&1 || need+=("Docker, running (for the 3DS build; or set DEVKITPRO)")
fi
if [ ${#need[@]} -gt 0 ]; then
  say "  Missing: ${need[*]}. For example:"
  say "    Debian, Ubuntu: sudo dpkg --add-architecture i386 && sudo apt update"
  say "                    sudo apt install python3 git gcc-multilib cmake ninja-build pkg-config libsdl2-dev:i386"
  say "    Fedora:         sudo dnf install python3 git gcc cmake ninja-build pkgconf glibc-devel.i686 SDL2-devel.i686"
  say "    Arch:           enable [multilib], then sudo pacman -S python git gcc cmake ninja pkgconf lib32-sdl2"
  fail "install them, then run ./setup.sh again."
fi
if [ ! -f "$PCR/runtime/win16/identity/host.c" ]; then
  say "  Fetching pcrecomp (branch w311) into $PCR"
  git clone -q --depth 1 -b w311 https://github.com/sp00nznet/pcrecomp "$PCR" || fail "could not clone pcrecomp."
fi
say "  ok"

# ---- 2-3. the disks and the lift --------------------------------------------------
step 2 "Reading your Windows 3.11 disks and lifting them to C (a few minutes)"
if [ -f work/w16/mem_image.bin ] && [ -d work/root/WINDOWS ] && [ -z "$FORCE" ]; then say "  already done (--force to redo)"
else
  [ -n "$GAME" ] || fail "give the folder with your Windows 3.11 disk images: ./setup.sh DIR"
  python3 tools/setup.py --game "$GAME" --pcrecomp "$PCR" || exit 1
fi
n=3
if want pc; then
  step $n "Building build-linux/w311 (10 to 20 minutes)"; n=$((n + 1))
  G=; command -v ninja >/dev/null && G="-G Ninja"
  cmake -S . -B build-linux $G -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-m32 -DPCRECOMP="$PCR" >/dev/null || fail "CMake could not configure the build."
  cmake --build build-linux -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" || fail "the build failed."
fi
if want 3ds; then
  step $n "Building the 3DS version (devkitARM; 10 to 20 minutes)"; n=$((n + 1))
  bash tools/build3ds.sh "$PCR" || fail "the 3DS build failed."
fi

# ---- launchers --------------------------------------------------------------------
step $n "Done"
if want pc; then
  L="Windows 3.11 (recomp).sh"
  # the boot task runs on the main thread, and lifted loops that span functions recurse deeply
  printf '#!/bin/sh\ncd "$(dirname "$0")" && ulimit -s 65536 2>/dev/null; exec build-linux/w311 --root work/root --sys work/w311/sys --image work/w16/mem_image.bin "$@"\n' > "$L"
  chmod +x "$L"
  say "  ./$L"
fi
want 3ds && say "  3DS: copy what is in 3ds-sd/ to your SD card's root (3ds/w311.3dsx, 3ds/win311/)."
exit 0
