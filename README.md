# Windows 3.11 — Static Recompilation

Static recompilation of **Windows 3.11**'s own 16-bit kernel,
KRNL386, GDI and USER, and the programs they run, from your own install floppies
to native code: on Windows, on Linux, and on a New 3DS. It is built
on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain (branch `w311`).
It is the sister of [win98](https://github.com/sp00nznet/win98), and its clean
case: no kernel32 and no VxDs. Siblings: [win95](https://github.com/sp00nznet/win95),
[winnt4](https://github.com/sp00nznet/winnt4), [win2000](https://github.com/sp00nznet/win2000)
and [winxp](https://github.com/sp00nznet/winxp).
This is not an emulator or a reimplementation: it runs Microsoft's own code, recompiled.

![Program Manager as the shell](docs/img/progman.png)

## What it adds to pcrecomp

- A Win16-only guest: KRNL386's own BootStrap, GDI and USER on stand-in drivers.
- Task switching: each Win16 task runs on a host fiber, so Solitaire, Notepad,
  Paintbrush and Clock run beside Program Manager.
- `ne_lift` fixes found here: chains of skip idioms, same-segment far calls,
  stack-switch calls ([survey](docs/survey.md#stage-3-4-session-2)).
- A KWAJ expander for the floppies (pcrecomp `tools/formats/msexpand.py`).

## Getting Started

You need **your own copy** of Windows 3.11: the six 1.44 MB retail disk images
(`DISK1.IMG` to `DISK6.IMG`), or a `.zip` or `.7z` of them. Windows for Workgroups
3.11 does not work: its USER, SHELL, OLECLI and WINFILE differ from the files the
lift was made from, and the setup checks all 16. Nothing from Windows is in this
repository; the expanded files and the lifted C go into the gitignored `work/`.

**The easy way:** the installer on the [releases page](https://github.com/sp00nznet/win311-recomp/releases)
(Windows or Linux). Choose the folder with your disks, tick what to build, then Build.

**From a clone**, next to pcrecomp's `w311` branch (the setup clones it to
`../pcrecomp-w311` if it is missing):

```
Setup.cmd -Game D:\disks                      # Windows: this PC (build\w311.exe)
Setup.cmd -Game D:\disks -Targets pc,3ds      # and the 3DS (in Docker)
./setup.sh --targets pc ~/disks               # Linux: build-linux/w311 (32-bit, SDL2)
./setup.sh --targets 3ds ~/disks              # only the 3DS
```

Only the targets you name are built, and only their tools are checked or installed:

| Target | Built with | Output |
|---|---|---|
| `pc` on Windows | Visual Studio 2022 (x86), CMake, Ninja | `Windows 3.11 (recomp).cmd` |
| `pc` on Linux | gcc `-m32`, SDL2 for i386, CMake | `Windows 3.11 (recomp).sh` |
| `3ds` | devkitARM (`devkitpro/devkitarm` in Docker, or `DEVKITPRO`) | `3ds-sd/`: copy it to the SD card's root |

The setup reads the floppies itself (FAT12, MS COMPRESS) with Python's standard library.
The steps by hand are in [docs/building.md](docs/building.md); the 3DS port is in [docs/3ds.md](docs/3ds.md).

## Status

**Stage 4 of 4 in progress.** Program Manager runs as the shell and starts apps.

| | |
|---|---|
| Stages done | 3 of 4 (survey; KRNL386 + GDI + USER boot; Program Manager as the shell) |
| Modules lifted | 16 (`tools/modules.txt`) |
| Apps started from Program Manager | Solitaire, Notepad, Paintbrush, Clock |
| Win98 gates on the `w311` runtime | 11 of 11 pass |

Open: Write stops at "Not enough memory", File Manager stops early, program
icons fall back to the default, Clock has no face (no TrueType font). Details in
[docs/survey.md](docs/survey.md).

## Screenshots

From the guest's own framebuffer.

| | |
|---|---|
| ![Minesweeper](docs/img/winmine.png) | ![Solitaire](docs/img/sol.png) |
| Minesweeper on 3.11's own USER/GDI | Solitaire, started from Program Manager |
| ![Paintbrush](docs/img/pbrush.png) | ![Notepad](docs/img/notepad.png) |
| Paintbrush | Notepad |
| ![Clock](docs/img/clock.png) | ![Linux](docs/img/linux.png) |
| Clock | The Linux build (SDL2) |
| ![3DS](docs/img/3ds.png) | |
| On a New 3DS (Azahar): 1:1 on top, the whole desktop below | |

## Documentation

- [docs/building.md](docs/building.md): prerequisites, the build by hand, running and screenshots
- [docs/3ds.md](docs/3ds.md): the portable host and the 3DS port
- [docs/survey.md](docs/survey.md): the kernel boundary, toolkit gaps, each stage and its fixes

## License

MIT for this repository's own code ([LICENSE](LICENSE)). Windows 3.11 is
© Microsoft Corporation; none of its files, and nothing generated from
them, is in this repository.
