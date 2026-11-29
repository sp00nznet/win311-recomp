# Changelog

## 0.1.0 (2026-11-29)

The first release.

- Windows 3.11's own KRNL386, GDI and USER, Program Manager and 12 more modules, lifted to C
  on pcrecomp's `w311` branch. Program Manager runs as the shell and starts Solitaire,
  Minesweeper, Notepad, Paintbrush and Clock.
- Setup from your own disks: `Setup.cmd` (Windows) and `setup.sh` (Linux) read the floppy
  images (FAT12) and the MS COMPRESS files with Python's standard library, check the 16 modules
  against the ones the lift was made from, lift, and build only the targets asked for:
  - `pc` on Windows: the native32 host (`build\w311.exe`);
  - `pc` on Linux: the portable host, 32-bit, in an SDL2 window (`build-linux/w311`);
  - `3ds`: the portable host for a New 3DS (`3ds-sd/`), with devkitARM in Docker.
- An installer (recomp-launcher) for Windows and Linux on the release page, with
  "This computer" and "Nintendo 3DS" as the choices.

Known gaps: Write stops at "Not enough memory", File Manager stops early, program icons are
the default one, and Clock has no face. The 3DS build has run only in Azahar so far.
