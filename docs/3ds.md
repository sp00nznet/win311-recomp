# Windows 3.11 on the Nintendo 3DS

## Status

**PC.** The portable host is done. `w311p` boots Windows 3.11 to Program Manager and launches
Solitaire from a scripted double-click. Its pictures match those from the Windows host, `w311`.

**3DS.** The 3DS build is being brought up on the same code.

## How it is built

The 3DS cannot use the Windows host, `native32`/`vxd32`. That host needs three things the 3DS
does not have:
- identity memory: the guest's linear addresses are the host's own, with real-mode memory at
  10000h;
- Windows fibers and threads;
- Win32 file calls.

pcrecomp's `runtime/win16/identity` now has a portable host instead, `host.c`, selected with
`RECOMP_W16_BASED`.

**Based memory.** Guest linear address L is host address `g_w16_mem + L`, in one arena.
- The lifted code is unchanged: `cpu->mem` is the arena's base, so every guest access is
  `mem[L]`.
- The host side converts addresses with `W16_P` (guest to host) and `W16_A` (host to guest),
  defined in `cpu.h`.
- Addresses are 32-bit and wrap, so a host static below the arena is still reachable from the
  guest. On a 32-bit host that is all of memory.

**The arena's layout.**
- The first 110000h bytes are what a DOS box has: the IVT, BIOS data, DOS's tables and the
  first megabyte.
- DPMI blocks come from the top down.
- DPMI 0500 reports the arena's free space, less 4 MB kept for the host.

**The LDT.** The LDT is vxd32's, unchanged.

**DOS.** int 21h's file services run on POSIX `open`/`read`/`lseek`. Every path is boxed under
the guest's `C:\`. Find-first and find-next list the host directory and match the spec against
8.3 names.

**Tasks.** Each Win16 task is a fiber. On Windows that is a Windows fiber. On ARM it is a
20-line context switch that saves r4-r11, sp, lr and d8-d15. Unwinding back to a far call uses
`setjmp`/`longjmp` in place of SEH.

**No threads.** The Windows host has an input thread and a timer thread. Here both are
`drv16_poll`, which runs whenever the guest idles (int 28h, int 2Fh 1689h). It delivers:
- the tick dword;
- the SYSTEM.DRV timers that are due;
- queued mouse and keyboard events, each to its driver procedure on a private stack, as the
  interrupt would.

The `W16_INPUT` and `W16_SHOT` scripts work the same way on both hosts.

**What is left out.** Win98's paths are not in the portable host: kernel32, VWIN32 and the
registry.

## The 3DS build (`w311port.c`)

**The desktop.**
- It is 640x480 (drv16's `FB_W`/`FB_H`).
- The bottom screen shows the whole desktop, halved by averaging 2x2 pixels.
- The top screen shows 400x240 of the desktop 1:1 around the pointer, with the arrow drawn in.
- Both screens refresh at most 30 times a second, from the idle hook.

**Controls.**

| Control | Does |
|---|---|
| Stylus | Moves the pointer and holds the left button |
| L + stylus | Right button |
| A / B | Left / right button |
| Circle pad, d-pad | Move the pointer |
| START | Enter |
| Y | Esc |
| X | Opens the system keyboard; what you type goes in as keys |
| SELECT + START | Quit |

**Memory.**
- The arena is 40 MB.
- The main thread's stack is 8 MB; the boot task runs on it.
- Each further task gets a 1 MB fiber stack.

**Files.** Everything lives in `sdmc:/3ds/win311/`:
- `root/`, the guest's `C:\` (`work/root`, after `tools/mkgrp.py`);
- `sys/KRNL386.EXE` and `sys/VGA.DRV`;
- `mem_image.bin`;
- optionally `args.txt`, which gives a command line. `KEY=VALUE` words in it set the
  environment, for example `W16_SHOT=30 W16_INPUT=...`.

## Building

```
cmake --build build --target w311p     # the PC build of the portable host (MSVC, build.cmd)
cmake -B build-3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-3ds                 # w311.3dsx
```
