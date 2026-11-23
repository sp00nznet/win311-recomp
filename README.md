# win311-recomp

Windows for Workgroups 3.11's own 16-bit kernel, statically recompiled with
[pcrecomp](https://github.com/sp00nznet/pcrecomp) (branch `w311`) and run on a
modern Windows host, with no emulator. Sister of win98-recomp, and the clean
case of it: no kernel32, no VxDs, just KRNL386, GDI and USER on a DPMI host.

**This repository contains no Windows code or data.** Everything from your
floppies (expanded files, lifted C) goes into the gitignored `work/` and `src/gen/`.

How it works: the same as win98-recomp ([its architecture](../win98/docs/architecture.md)),
minus the 32-bit half. Notes per stage: [docs/survey.md](docs/survey.md).

## Status

| Stage | What | State |
|---|---|---|
| 1 | Extract + survey the kernel boundary | done: KWAJ expander (pcrecomp `tools/formats/msexpand.py`), `tools/survey.py`, docs/survey.md |
| 2 | KRNL386 + GDI + USER boot, a Win16 app runs | done: Win 3.11's own KRNL386 BootStrap, GDI and USER (OEM bitmaps, fonts) come up; Minesweeper runs as the shell |
| 3 | Program Manager as the shell | done: Main, Accessories and Games load with icons and captions |
| 4 | Apps from Program Manager | Solitaire, Notepad, Paintbrush and Clock start as tasks of their own (each task on a host fiber); Write starts and stops at "Not enough memory"; File Manager stops early (a near return in its seg 6) |

![Program Manager as the shell](docs/img/progman.png)
![Minesweeper on Windows 3.11's own USER/GDI](docs/img/winmine.png)
![Solitaire, started from Program Manager](docs/img/sol.png)
![Paintbrush](docs/img/pbrush.png)
![Notepad](docs/img/notepad.png)
![Clock](docs/img/clock.png)

## Building

Visual Studio 2022 (x86 tools), CMake, Ninja, Python 3 with `capstone`, 7-Zip,
pcrecomp's `w311` branch at `../pcrecomp-w311` (or `PCRECOMP`).

```
7z x <your WfW 3.11 .7z>                       # the 1.44 MB disk images
7z e -owork\w311\disks diskNN.img              # each disk
py -3 ..\pcrecomp-w311\tools\formats\msexpand.py work\w311\disks work\w311\sys
sh tools/relink.sh                             # ne_link (tools/modules.txt, tools/seeds.json) + build.cmd
py -3 tools/mkgrp.py work/root/WINDOWS         # PROGMAN.INI + MAIN/ACCESSOR/GAMES.GRP (after a first boot made work/root)
oot\WINDOWS          # PROGMAN.INI + MAIN/ACCESSOR/GAMES.GRP (after a first boot made work
oot)
W311_SHELL=winmine.exe sh tools/run.sh         # boot once, muted, no window; log in work/run.log
W16_SHOT=25,40 W16_SHOT_OUT=out/pm sh tools/run.sh   # + the guest's framebuffer at 25 s and 40 s
sh tools/seedloop.sh                           # run, seed each unlifted target it stops at, relink, repeat
sh tools/launch.sh sol 467 122                 # double-click an icon, shot in out/sol_45.png (launchloop.sh: seeding too)
```

Never runs anything from your disks: only the lifted build, muted, with every
path boxed under `work/root` (the guest's C:\). Screenshots come from the guest's
own framebuffer (`W16_SHOT=T1,T2 W16_SHOT_OUT=out/x`), never from the desktop.

## License

MIT. Windows for Workgroups is Microsoft's; bring your own copy.
