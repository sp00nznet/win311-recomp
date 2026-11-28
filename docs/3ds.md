# Windows 3.11 on the Nintendo 3DS: the port plan

Status: **planned**, nothing built for the 3DS yet. The PC host boots Windows 3.11 OEM (the plain 3.11 disks,
not Workgroups: every module in `tools/modules.txt` is on them) to Program Manager with Main, Accessories and Games.

## What was measured (2026-11-27)
- The lift (309 segments, a 1.46 MB image) compiles for ARM (devkitARM, `-march=armv6k -O2`) with one change:
  `__declspec(thread)` defined away (`-D__declspec(x)=`; one CPU, one guest thread at a time).
- All of it is **38 MB of ARM code** at `-O2` (UT99 was 139 MB). A New 3DS (124 MB for an application, more in
  extended mode) holds it with room for the guest; an old 3DS (64 MB) probably does not. Try `-Os` before deciding.
- `drv16.c` (DISPLAY/KEYBOARD/MOUSE/SYSTEM stand-ins) already draws in C into a 16-bit 5-6-5 framebuffer, text
  included, from 3.11's own raster fonts. Windows-only there: the window and its message loop (`fb_window`,
  `fb_thread`), the input thread, the tick thread, `cp_convert` (MultiByteToWideChar), `MapVirtualKey`, and Marlett
  (a Win98 TrueType path 3.11 never takes).
- The Win16 side calls about 20 functions of native32/vxd32: the LDT (`native32_w9x_desc`, `_alloc_sel`,
  `_set_sel`, `_ldt`, `_ldt_alias`, `_next_sel`), DOS (`_int21`, `_cwd`, `_set_psp`), tasks (`_yield`, `_wait`,
  `_switch_to`, `_crst`), boot (`native32_init`, `_hold_image`, `_hold_range`) and `_reg16`.

## The work, in order
1. **Memory.** Identity mode makes a guest linear address the host address (`cpu->mem` 0, `W16_LIN` maps
   0-FFFFh to a host block). The 3DS cannot map 0x10000 (real mode) or 0x04050000 (the image). Make it based:
   guest linear L lives at host 0x08000000 + L, the 3DS heap region. Override libctru's `__system_allocateHeaps`
   so its heap is mapped from 0x08000000 but newlib's `sbrk` starts above the guest's fixed regions (low memory,
   real mode, the image at L 0x04050000, the DPMI arena between). `W16_LIN(a)` becomes `a + BASE`;
   every host pointer handed to the guest (about 240 `(uintptr_t)` casts in identity.c, drv16.c and the vxd32
   parts kept) becomes `p - BASE`. New 3DS only at first.
2. **A slim host instead of native32/vxd32**: the LDT as a plain table, int 21h file services on newlib (paths
   boxed under `sdmc:/3ds/win311/root`), int 31h DPMI on the arena, int 2Fh/1Ah/16h as vxd32 answers them.
3. **Tasks.** Each Win16 task is a Windows fiber (`identity.c` `CreateFiberEx`/`SwitchToFiber`). On the 3DS: one
   libctru thread per task, handing a single token over (only one runs; the switch is a signal and a wait).
   `__try` around the dispatch lookups becomes plain calls.
4. **Display and input.** `drv16.c` behind `#ifdef __3DS__`: a 640x480 desktop (SYSTEM.INI), the whole of it
   averaged 2x2 on the bottom screen with the stylus as the mouse, 1:1 around the pointer on the top screen
   (Warcraft II's `present_3ds.c`); keys from the buttons and the system keyboard; the tick from `osGetTime`.
5. **Build and data.** A 3DS CMake target (the w16 library, identity.c, drv16.c, the slim host), and the guest's
   `C:\` (`work/root`) plus `mem_image.bin` on the SD card.

First milestone: KRNL386's BootStrap running on the 3DS to Program Manager's first paint.
