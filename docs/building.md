# Building win311-recomp by hand

Setup.cmd and setup.sh (README) do all of this; these are the same steps by hand, in order.

## Prerequisites

Visual Studio 2022 (x86 tools), CMake, Ninja, Python 3, 7-Zip,
and pcrecomp's `w311` branch at `../pcrecomp-w311` (or `PCRECOMP`).

## Steps

```
7z x <your WfW 3.11 .7z>                       # the 1.44 MB disk images
7z e -owork\w311\disks diskNN.img              # each disk
py -3 ..\pcrecomp-w311\tools\formats\msexpand.py work\w311\disks work\w311\sys
sh tools/relink.sh                             # ne_link (tools/modules.txt, tools/seeds.json) + build.cmd
py -3 tools/mkgrp.py work/root/WINDOWS         # PROGMAN.INI + MAIN/ACCESSOR/GAMES.GRP (after a first boot made work/root)
W311_SHELL=winmine.exe sh tools/run.sh         # boot once, muted, no window; log in work/run.log
W16_SHOT=25,40 W16_SHOT_OUT=out/pm sh tools/run.sh   # + the guest's framebuffer at 25 s and 40 s
sh tools/seedloop.sh                           # run, seed each unlifted target it stops at, relink, repeat
sh tools/launch.sh sol 467 122                 # double-click an icon, shot in out/sol_45.png (launchloop.sh: seeding too)
```

## Safety

Nothing from your disks is ever run: only the lifted build, muted, with every
path boxed under `work/root` (the guest's C:\). Screenshots come from the guest's
own framebuffer (`W16_SHOT=T1,T2 W16_SHOT_OUT=out/x`), never from the desktop.

## How it works

The same as win98-recomp ([its architecture](https://github.com/sp00nznet/win98/blob/main/docs/architecture.md)),
minus the 32-bit half. Notes per stage: [survey.md](survey.md).
