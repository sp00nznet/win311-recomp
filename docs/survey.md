# Windows 3.11 survey

Stage 1: the kernel boundary. `py -3 tools/survey.py work/w311/sys/*.EXE` reproduces the table
(a linear sweep of each NE code segment, so the counts are upper bounds).

## The sources

Both images bring KWAJ-compressed files (`FOO.EX_`, method 3: LZ77 + Huffman), not SZDD.
pcrecomp's new `tools/formats/msexpand.py` unpacks SZDD and KWAJ 0-3. The "Windows 3.11
(Retail Full)" image's KRNL386/GDI are byte-identical to WfW 3.11's and its KRNL386 calls
itself "Windows for Workgroups 3.11", so this repo works from `work/w311/sys` and treats the
two as one kernel.

## Kernel boundary

Windows 3.1 has no kernel32 and no VxD services in standard mode. KRNL386 leaves through:

| Module | int 21h | int 2Fh | int 31h (DPMI) | other |
|---|---|---|---|---|
| KRNL386.EXE | 56 (25h/35h vectors, 3Dh..40h files, 4Bh exec, 52h list of lists, DCh NetWare) | 1600h (enhanced?), 1684h (VxD entry), 1687h (DPMI), 1689h, 168Ah ("MS-DOS" API: LDT alias) | 74 (descriptors, 0500/0501 memory, 0202/0203 exception vectors, 0300 real-mode int) | int 41h (debugger), 10h, 11h |
| GDI.EXE | 9 | - | 2 | - |
| USER.EXE | 11 | 1684h, 4B20h | 12 | static imports of SYSTEM, KEYBOARD, MOUSE, DISPLAY (101-104), SOUND.17, COMM |
| WINFILE.EXE | 28 | 1500h/150Bh (MSCDEX) | - | int 13h/25h/26h (raw disk: refused) |

Answered by pcrecomp `runtime/win16/identity` as a DPMI host in standard mode (int 2Fh 1600h:
AL=0, no WIN386). What Windows 3.1 needed that Win98 did not:

- **DOS's own tables.** BootStrap opens CON five times, scans memory for the five SFT entries
  to learn their size, then walks int 21h 52h's SFT chain and links a block if there are fewer
  than 127 files. identity.c now keeps a list of lists at 0060:0000 and an SFT at 0070:0000,
  named on every open. DOS device names open the host's NUL (vxd32 `dos_device`).
- **THHOOK.** KERNEL's selector table is found through THHOOK (export 332) at run time:
  218h here, 121Ch in Win98 (the old code had 121Eh = THHOOK+2 baked in).
- **cs:[30h].** Win 3.11 keeps its DGROUP selector at cs:[30h] (Win98: cs:[2]).
- **Self-copy.** BootStrap copies seg 1 to 1010:0000 and far-jumps into the copy before the
  selector table exists; identity.c recognises a code selector whose bytes match a lifted
  segment and rebinds SEG_n to it.
- **The NE header under the stack.** BootStrap is entered with sp = its NE header; the host's
  far return no longer overwrites "NE" (GetExePtr checks it).
- **Driver resources.** GDI's LibEntry does FindResource(DISPLAY, "fonts", "oembin"); the
  display stand-in now carries VGA.DRV's resource table and data (copied from your disks at run
  time, no code).
- **3.1 driver ABI.** KEYBOARD.Inquire returns 6 (USER FatalExits otherwise); USER imports
  DISPLAY.101-104 and SOUND.17 statically.

## Toolkit gaps found

- Relocated immediates of non-lifted imports are baked as FFFF:FFFF (USER's
  CreateSystemTimer(0, DISPLAY.CheckCursor)); KRNL386 fixes the segment bytes, the lifted
  constant never sees it. Worked around in drv16; the lifter should read such immediates from
  the fixed-up segment.
- Overlapping entry points (KERNEL 1:493C/493F/4942, `mov bx, 0B1B1h` hiding `mov cl, 1`) and
  branches into undecoded code are missed by the native code map; seeds (tools/seeds.json,
  `seed_misses.py` now reads identity's "unlifted target" / "near call miss" lines).
- ne_lift's "unlifted branch target" offset was wrong when lift16's base was not the segment
  file offset; it now takes the instruction's own target.

## Where it stands

- KRNL386 BootStrap, GDI and USER initialise on the stand-in drivers (USER loads the OEM
  bitmaps and fonts from the display stand-in's VGA.DRV resources). Minesweeper runs as the
  shell (`W311_SHELL=winmine.exe`), docs/img/winmine.png. Its caption text is missing and its
  tiles draw as hatch: brushes/text on the 16-bpp stand-in, not followed yet.
- Program Manager runs as the shell (docs/img/progman.png): frame, menus, MDI client, its
  message boxes. GetPrivateProfileString returns `C:\WINDOWS\MAIN.GRP` for Group1, yet PROGMAN
  `_lopen`s an empty name from its group window's data (seg4 018E: `[GetWindowWord(hwnd,0)+8]`),
  with ds its own DGROUP. Next: follow where that string is stored (LocalAlloc/lstrcpy in
  PROGMAN's group creation).
- Also open: the `push ds; pop ax` prologue of an application's exports. Win 3.1's loader does
  not NOP it here (USER calls window procedures with ds = hInstance); a lift-time NOP broke
  PROGMAN's internal `push cs; call` sites, so it was reverted.
- Win98 gates were not re-run on the w311 branch. The new behaviour is off unless the host sets
  it (g_drv_win31, g_w16_call_keep, THHOOK/kdgofs defaults are Win98's), except: identity's
  int 21h 47h (now the boxed cwd, error 15 for drives other than C:), vxd32's error 15 for
  bad drives, DOS device names to NUL, the not-yet-bound code selector compare in seg_of,
  and ne_lift's wider pop-return detection (only on a re-lift). Run win98's check_*.sh on w311
  before merging.

## Stage 3-4 (session 2)

Root causes found, all fixed in pcrecomp `w311`:

- **Program Manager's empty group path**: USER's GetWindowWord (2:0B27 `mov cl,1`, then `test ax,85B1` /
  `test ax,81B1` hiding 0B2A and 0B2D) fell into GetClassWord's entry 0B2D (cl=81): it read the class
  word, not the window's. ne_lift now follows a chain of skip idioms, and a seeded entry counts as a known
  one (the same shape broke SetWindowWord once 0B57 was seeded). The `'%s'` was PROGMAN passing no argument.
- **Groups**: mkgrp wrote cbHeader 268 (header + both planes); PROGMAN cuts cbHeader bytes at pHeader when it
  converts icons, so the group shrank below zero ("Extremely Low on Memory"). 12 now.
- **Captions**: USER 1:196A (GetWindowText) pushes 198B and `ret`s into it from 19C3 after a far call in its
  own segment. Same-segment direct far calls did not name their segment, so the near-ret continuation never
  ran and the caller's bp was the callee's: every caption ExtTextOut went off-screen.
- **Minesweeper's hatch**: NUMCOLORS -1 compared signed (<= 2: black-and-white bitmaps). 3.1 hears 32767.
- **Input**: 3.1's scheduler idles in int 2Fh 1689h / int 28h; the machine is handed over there now.
- **Tasks**: Reschedule (1:81A3) switches ss:sp between TDBs. Each task runs on a host fiber
  (identity.c w16_stack_switch, called after every `mov ss,r; mov sp,r`); a parked task resumes where it
  switched away. Solitaire, Notepad, Paintbrush, Clock run beside Program Manager.
- Imports by name into lifted modules (PBRUSH.EXE -> PBRUSH.DLL), DISPLAY EnumDFonts/EnumObj, int 21h
  36h/56h/440Dh, int 25h/26h refused, MSCDEX absent.

Win98 gates (win98's own lift, built with the `w311` runtime in `build-w311chk`, unique desktop):
check_w16, winmine, sol, notepad, calc, run, startprog, explorer, mycomp, close and m1 all pass. Win98 was not
re-lifted with the new ne_lift (skip-idiom chains, same-segment callseg, stack-switch calls, names): its next
re-lift should re-run the gates.

Open: Write ("Not enough memory" at start), File Manager (seg 6 near ret into 0600 under a far call), real
program icons (ExtractIcon falls back to the default), Clock's face (no TrueType/vector font).
