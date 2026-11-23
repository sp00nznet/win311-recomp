# Windows for Workgroups 3.11 — Static Recompilation

Static recompilation of **Windows for Workgroups 3.11**'s own 16-bit kernel,
KRNL386, GDI and USER, and the programs they run, from your own install floppies
to native code on a modern Windows host, on a DPMI host. It is built
on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain (branch `w311`).
It is the sister of [win98](https://github.com/sp00nznet/win98), and its clean
case: no kernel32 and no VxDs. Siblings: [win95](https://github.com/sp00nznet/win95),
[winnt4](https://github.com/sp00nznet/winnt4), [win2000](https://github.com/sp00nznet/win2000),
[winxp](https://github.com/sp00nznet/winxp), [neptune-recomp](https://github.com/sp00nznet/neptune-recomp),
[whistler-recomp](https://github.com/sp00nznet/whistler-recomp), [winxp64-recomp](https://github.com/sp00nznet/winxp64-recomp),
[vista-recomp](https://github.com/sp00nznet/vista-recomp) and [thinpc-recomp](https://github.com/sp00nznet/thinpc-recomp).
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

You need **your own copy** of Windows for Workgroups 3.11 (its 1.44 MB disk
images). Nothing from it is in this repository; the expanded files and the lifted
C go into the gitignored `work/` and `src/gen/`.

There is no Setup.cmd yet. The build is by hand, step by step, in
**[docs/building.md](docs/building.md)**.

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
| ![Clock](docs/img/clock.png) | |
| Clock | |

## Documentation

- [docs/building.md](docs/building.md): prerequisites, the build by hand, running and screenshots
- [docs/survey.md](docs/survey.md): the kernel boundary, toolkit gaps, each stage and its fixes

## License

MIT for this repository's own code ([LICENSE](LICENSE)). Windows for Workgroups
3.11 is © Microsoft Corporation; none of its files, and nothing generated from
them, is in this repository.
