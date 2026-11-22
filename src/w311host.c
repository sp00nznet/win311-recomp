/*
 * w311host: Windows 3.11's own KRNL386, GDI and USER (lifted by ne_link,
 * NE_IDENTITY_SEL=1, Win16 identity mode) booted with no 32-bit Windows
 * underneath. Windows 3.1 has no kernel32: the host plays DOS and the DPMI
 * host (pcrecomp runtime/win16/identity), the drivers are pcrecomp's
 * stand-ins (drv16.c), and KRNL386's own BootStrap does the rest, as it
 * does after WIN.COM / DOSX.EXE on a real PC.
 *
 *   build\w311.exe [--mute] [--watchdog S]
 *   W311_SHELL=progman.exe   SYSTEM.INI shell= (default progman.exe)
 *   W16_WINDOW=1             show the display stand-in's window
 *
 * The guest's C:\ is work/root (vxd32 boxes every path under it).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "cpu.h"
#include "mem_layout.h"

void native32_init(void);
void native32_hold_range(uint32_t base, uint32_t size);
int native32_hold_image(const char* path, uint32_t base);
void native32_w9x_ldt(uint16_t alias_sel, uint32_t* ldt_base);
void native32_w9x_set_sel(uint16_t sel, uint32_t base, uint32_t limit, int code);
uint16_t native32_w9x_alloc_sel(uint32_t base, uint32_t limit);
uint8_t* native32_w9x_desc(uint16_t sel);
uint32_t w16_real_base(void);
void w16_drv_write(const char* sysdir);
int w16_enter(uint32_t target);
extern int (*native32_w16_enter)(uint32_t target);
int w16_call(CPU*);
void mach_enter(void);
void mach_leave(void);
void native32_mute(void);

#define SEL(n) ((uint16_t)(((n) << 3) | 7))

static const char* g_sys = "work\\w311\\sys";
static char g_root[MAX_PATH];
static DWORD g_watchdog_s;

/* 32-bit side: none. native32's dispatch has nothing in it. */
typedef void (*recomp_func_t)(void);
recomp_func_t native32_w9x_lookup(uint32_t va);
recomp_func_t recomp_lookup_manual(uint32_t va) { return native32_w9x_lookup(va); }
void recomp_not_lifted(uint32_t va) {
    fprintf(stderr, "\n[not-lifted] 32-bit 0x%08X\n", va);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 2);
}

#include <dbghelp.h>
/* The host C callers of a fault, with lines: which lifted function it was in. */
void w311_where(CONTEXT* c0) {
    CONTEXT c = *c0;
    STACKFRAME64 sf = { 0 };
    IMAGEHLP_LINE64 ln = { sizeof ln };
    DWORD disp = 0;
    SymSetOptions(SYMOPT_LOAD_LINES);
    SymInitialize(GetCurrentProcess(), NULL, TRUE);
    sf.AddrPC.Offset = c.Eip; sf.AddrFrame.Offset = c.Ebp; sf.AddrStack.Offset = c.Esp;
    sf.AddrPC.Mode = sf.AddrFrame.Mode = sf.AddrStack.Mode = AddrModeFlat;
    for (int i = 0; i < 10 && StackWalk64(IMAGE_FILE_MACHINE_I386, GetCurrentProcess(), GetCurrentThread(), &sf, &c,
                                          NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL); i++) {
        char sb[sizeof(SYMBOL_INFO) + 128]; SYMBOL_INFO* si = (SYMBOL_INFO*)sb; DWORD64 d64 = 0;
        si->SizeOfStruct = sizeof(SYMBOL_INFO); si->MaxNameLen = 127;
        fprintf(stderr, "    #%d %s", i, SymFromAddr(GetCurrentProcess(), sf.AddrPC.Offset, &d64, si) ? si->Name : "?");
        if (SymGetLineFromAddr64(GetCurrentProcess(), sf.AddrPC.Offset, &disp, &ln)) fprintf(stderr, " %s:%lu", ln.FileName, ln.LineNumber);
        fputc('\n', stderr);
    }
}

static LONG CALLBACK crash(EXCEPTION_POINTERS* ep) {
    EXCEPTION_RECORD* r = ep->ExceptionRecord;
    if ((r->ExceptionCode & 0xF0000000u) != 0xC0000000u) return EXCEPTION_CONTINUE_SEARCH;
    if (r->ExceptionCode == 0xC0000005u && r->NumberParameters > 1 && r->ExceptionInformation[0] == 8)
        return EXCEPTION_CONTINUE_SEARCH;   /* an execute fault: native32's bridge */
    fprintf(stderr, "\n=== fault 0x%08lX at %p (addr %08lX) thread %lu ===\n", r->ExceptionCode, r->ExceptionAddress,
            r->NumberParameters > 1 ? (unsigned long)r->ExceptionInformation[1] : 0ul, GetCurrentThreadId());
    if (getenv("W311_PEEK")) {   /* debug: W311_PEEK=hexaddr dumps 64 guest bytes there */
        const uint8_t* p = (const uint8_t*)(uintptr_t)w16_lin(strtoul(getenv("W311_PEEK"), NULL, 16));
        for (int i = 0; i < 64; i++) fprintf(stderr, "%02X%s", p[i], i % 16 == 15 ? "\n" : " ");
    }
    {   /* the lifted C line (with the PDB) */
        void w311_where(CONTEXT* c);
        w311_where(ep->ContextRecord);
    }
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_CONTINUE_SEARCH;
}

static DWORD WINAPI watchdog(LPVOID unused) {
    (void)unused;
    Sleep(g_watchdog_s * 1000);
    fprintf(stderr, "\n[watchdog] %lu s\n", g_watchdog_s);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 4);
    return 0;
}

static void copy_in(const char* name, const char* to) {
    char s[MAX_PATH], d[MAX_PATH];
    _snprintf(s, MAX_PATH, "%s\\%s", g_sys, name); s[MAX_PATH - 1] = 0;
    _snprintf(d, MAX_PATH, "%s\\%s\\%s", g_root, to, name); d[MAX_PATH - 1] = 0;
    CopyFileA(s, d, FALSE);
}

/* C:\WINDOWS as Win 3.1 setup lays it out: system files in SYSTEM, programs
 * and their help in WINDOWS. Rebuilt from your work/w311/sys each run. */
static void build_root(void) {
    static const char* const dirs[] = { "", "\\WINDOWS", "\\WINDOWS\\SYSTEM", "\\WINDOWS\\TEMP" };
    char p[MAX_PATH];
    for (int i = 0; i < 4; i++) { _snprintf(p, MAX_PATH, "%s%s", g_root, dirs[i]); CreateDirectoryA(p, NULL); }
    WIN32_FIND_DATAA fd;
    HANDLE f;
    _snprintf(p, MAX_PATH, "%s\\*", g_sys);
    if ((f = FindFirstFileA(p, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const char* e = strrchr(fd.cFileName, '.');
        int prog = e && (!_stricmp(e, ".EXE") || !_stricmp(e, ".HLP") || !_stricmp(e, ".BMP") || !_stricmp(e, ".GRP")
                         || !_stricmp(e, ".WRI") || !_stricmp(e, ".TXT"));
        if (!_stricmp(fd.cFileName, "KRNL386.EXE") || !_stricmp(fd.cFileName, "KRNL286.EXE") || !_stricmp(fd.cFileName, "GDI.EXE")
            || !_stricmp(fd.cFileName, "USER.EXE"))
            prog = 0;
        copy_in(fd.cFileName, prog ? "WINDOWS" : "WINDOWS\\SYSTEM");
    } while (FindNextFileA(f, &fd));
    FindClose(f);
    /* the stand-in drivers (no Microsoft code) over the setup disks' own; the
     * display stand-in carries VGA.DRV's resources (GDI's oembin "fonts",
     * USER's OEM bitmaps, cursors and icons), copied as data from your disks */
    {
        void w16_drv_resources(const char* drv, const char* path);
        char d[MAX_PATH];
        _snprintf(d, MAX_PATH, "%s\\VGA.DRV", g_sys); d[MAX_PATH - 1] = 0;
        w16_drv_resources("DISPLAY", d);
        extern int g_drv_win31; g_drv_win31 = 1;
    }
    _snprintf(p, MAX_PATH, "%s\\WINDOWS\\SYSTEM", g_root);
    w16_drv_write(p);
    _snprintf(p, MAX_PATH, "%s\\WINDOWS\\SYSTEM.INI", g_root);
    FILE* ini = fopen(p, "w");
    if (ini) {
        fputs("[boot]\nsystem.drv=system.drv\nkeyboard.drv=keyboard.drv\nmouse.drv=mouse.drv\n"
              "display.drv=display.drv\ncomm.drv=comm.drv\nsound.drv=sound.drv\nlanguage.dll=\n"
              "fonts.fon=vgasys.fon\nfixedfon.fon=vgafix.fon\noemfonts.fon=vgaoem.fon\n"
              "386grabber=\n286grabber=\nnetwork.drv=\n", ini);
        fprintf(ini, "shell=%s\n", getenv("W311_SHELL") ? getenv("W311_SHELL") : "progman.exe");
        fputs("\n[boot.description]\ndisplay.drv=pcrecomp host display\n\n[keyboard]\ntype=4\nsubtype=0\n\n[386Enh]\n\n[standard]\n", ini);
        fclose(ini);
    }
    _snprintf(p, MAX_PATH, "%s\\WINDOWS\\WIN.INI", g_root);
    if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES && (ini = fopen(p, "w"))) {
        fputs("[windows]\nload=\nrun=\nBeep=no\nSpooler=no\nNullPort=None\nDoubleClickSpeed=452\n"
              "[Desktop]\nPattern=(None)\nTileWallpaper=0\nWallpaper=(None)\n"
              "[fonts]\nMS Sans Serif 8,10,12,14,18,24 (VGA res)=SSERIFE.FON\n"
              "Courier 10,12,15 (VGA res)=COURE.FON\nMS Serif 8,10,12,14,18,24 (VGA res)=SERIFE.FON\n"
              "Small Fonts (VGA res)=SMALLE.FON\nSymbol 8,10,12,14,18,24 (VGA res)=SYMBOLE.FON\n", ini);
        fclose(ini);
    }
}

/* KRNL386's BootStrap, entered the way its MZ stub enters it after DOS EXEC
 * (pcrecomp's Win98 w16test KERNEL path, which this is the clean case of). */
static int boot(void) {
    FILE* f = fopen(W16_IMAGE, "rb");
    if (!f) { fprintf(stderr, "[w311] no %s\n", W16_IMAGE); return 1; }
    uint8_t* img = VirtualAlloc(NULL, RECOMP_IMAGE_SIZE + 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    size_t n = fread(img, 1, RECOMP_IMAGE_SIZE, f);
    fclose(f);
    if (n != RECOMP_IMAGE_SIZE) { fprintf(stderr, "[w311] image: %u bytes\n", (unsigned)n); return 1; }
    for (int s = 1; s <= RECOMP_NUM_SEG; s++)
        native32_w9x_set_sel(SEL(s), (uint32_t)(uintptr_t)img + SEG_SEGMENT_BASE[s], 0xFFFF, 1);
    native32_w16_enter = w16_enter;
    fprintf(stderr, "[w311] %u segments at %p, selectors %04X..%04X\n", RECOMP_NUM_SEG, (void*)img, SEL(1), SEL(RECOMP_NUM_SEG));

    const RecompModule* km = &RECOMP_MODULES[0];
    CPU r; memset(&r, 0, sizeof r);
    r.cs = SEL(km->cs); r.ip = km->ip;
    r.ds = r.di = SEL(km->dgroup);
    uint8_t* rm = (uint8_t*)(uintptr_t)w16_real_base();
    enum { W16_PSP = 0x1000 };   /* identity.c W16_PSP_PARA */
    uint8_t* psp = rm + W16_PSP * 16;
    psp[0] = 0xCD; psp[1] = 0x20;
    psp[0x80] = 0; psp[0x81] = 0x0D;
    static const char env[] = "PATH=C:\\WINDOWS;C:\\WINDOWS\\SYSTEM\0TEMP=C:\\WINDOWS\\TEMP\0windir=C:\\WINDOWS\0\0\1\0C:\\WINDOWS\\SYSTEM\\KRNL386.EXE";
    memcpy(rm + 0xA0000, env, sizeof env);
    *(uint16_t*)(psp + 0x2C) = 0xA000;
    *(uint16_t*)(psp + 2) = 0xA000;
    char kp[MAX_PATH];
    _snprintf(kp, MAX_PATH, "%s\\KRNL386.EXE", g_sys); kp[MAX_PATH - 1] = 0;
    if (!(f = fopen(kp, "rb"))) { fprintf(stderr, "[w311] no %s\n", kp); return 1; }
    /* e_minalloc = e_maxalloc = 0: DOS loads it high, image at the top of the
     * block, PSP at the bottom (GlobalInit's first arena is the image) */
    uint16_t mz[6];
    fread(mz, 2, 6, f);
    uint32_t isz = (mz[2] - (mz[1] ? 1u : 0u)) * 512u + mz[1] - mz[4] * 16u;
    uint16_t lp = (uint16_t)(0xA000 - (isz + 15) / 16);
    fseek(f, mz[4] * 16u, SEEK_SET); fread(rm + lp * 16u, 1, isz, f);
    uint8_t h[0x40]; uint16_t ne;
    fseek(f, 0x3C, SEEK_SET); fread(&ne, 2, 1, f);
    fseek(f, ne, SEEK_SET); fread(h, 1, sizeof h, f);
    uint16_t st = *(uint16_t*)(h + 0x22), al = *(uint16_t*)(h + 0x32), nseg = *(uint16_t*)(h + 0x1C);
    uint16_t dg = *(uint16_t*)(h + 0x0E);
    /* Every segment where DOS put it (Win98's host ran segs 1-3 from a private
     * copy; Win 3.11's BootStrap writes cs:[30h]/[32h] through a data alias of
     * its seg 1, then copies seg 1 down to 1010:0000 from the DOS image and
     * far-jumps into the copy: the writes must be in what it copies) */
    for (int s = 1; s <= nseg; s++) {
        uint16_t e[4];
        fseek(f, ne + st + (s - 1) * 8, SEEK_SET); fread(e, 2, 4, f);
        uint8_t* at = rm + lp * 16u + ((uint32_t)e[0] << al) - mz[4] * 16u;
        native32_w9x_set_sel(SEL(s), (uint32_t)(uintptr_t)at, 0xFFFF, 1);
    }
    {   /* THHOOK (export 332): where identity.c finds KERNEL's selector table */
        extern uint16_t g_w16_thhook, g_w16_kdgofs;
        g_w16_kdgofs = 0x30;   /* seg 1: mov ds, cs:[30h] */
        uint16_t et = *(uint16_t*)(h + 4), el = *(uint16_t*)(h + 6), ord = 1;
        uint8_t* t = malloc(el);
        fseek(f, ne + et, SEEK_SET); fread(t, 1, el, f);
        for (uint16_t i = 0; i + 2 <= el && t[i]; ) {
            uint8_t cnt = t[i], ty = t[i + 1]; i += 2;
            if (!ty) { ord += cnt; continue; }
            for (int k = 0; k < cnt; k++, ord++) {
                uint16_t off = ty == 0xFF ? *(uint16_t*)(t + i + 4) : *(uint16_t*)(t + i + 1);
                if (ord == 332) g_w16_thhook = off;
                i += ty == 0xFF ? 6 : 3;
            }
        }
        free(t);
        fprintf(stderr, "[w311] THHOOK at DGROUP:%04X\n", g_w16_thhook);
    }
    fclose(f);
    r.ax = 0x4B4F; r.es = W16_PSP;
    /* what the MZ stub hands BootStrap: ss = the load module, sp = si = its
     * NE header offset, ds = di = DGROUP, bx = alignment shift - 4 */
    r.ss = native32_w9x_alloc_sel(lp * 16u, 0xFFFF); r.sp = (uint16_t)(ne - mz[4] * 16u + 4);   /* less w16_call's far return: sp = si at entry */
    { extern int g_w16_call_keep; g_w16_call_keep = 1; }   /* ...which keeps the NE header's "NE" (GetExePtr checks it) */
    native32_w9x_desc(r.ss)[6] &= (uint8_t)~0x40;
    r.si = (uint16_t)(ne - mz[4] * 16u); r.cx = (uint16_t)(r.si + 0x200); r.bx = (uint16_t)(al - 4);
    fprintf(stderr, "[w311] KRNL386 BootStrap %04X:%04X ds %04X ss %04X:%04X\n", r.cs, r.ip, r.ds, r.ss, r.sp);
    mach_enter();
    int ran = w16_call(&r);
    mach_leave();
    fprintf(stderr, "[w311] BootStrap returned ran=%d ax=%04X\n", ran, r.ax);
    return 0;
}

static int g_argc;
static char** g_argv;
static int host_main(void) {
    for (int i = 1; i < g_argc; i++) {
        if (!strcmp(g_argv[i], "--mute")) SetEnvironmentVariableA("PCRECOMP_MUTE", "1");
        else if (!strcmp(g_argv[i], "--watchdog") && i + 1 < g_argc) g_watchdog_s = strtoul(g_argv[++i], NULL, 0);
        else if (!strcmp(g_argv[i], "--sys") && i + 1 < g_argc) g_sys = g_argv[++i];
    }
    GetFullPathNameA("work\\root", MAX_PATH, g_root, NULL);
    SetEnvironmentVariableA("NATIVE32_W9X_ROOT", g_root);
    native32_hold_range(0x10000, 0x100000);   /* real-mode memory at paragraph * 16 */
    native32_hold_image(NULL, 0);             /* relaunch with it reserved (returns in the child) */
    w16_real_base();
    build_root();
    native32_init();
    AddVectoredExceptionHandler(0, crash);
    if (g_watchdog_s) CloseHandle(CreateThread(NULL, 0, watchdog, NULL, 0, NULL));
    uint16_t w16_reserve_sels(void);
    uint32_t ldt;
    native32_w9x_ldt(w16_reserve_sels(), &ldt);
    return boot();
}

/* Win16 identity: segment n is selector SEL(n); stamp them before anything
 * else allocates, the LDT alias past them. */
uint16_t w16_reserve_sels(void) {
    for (int s = 1; s <= RECOMP_NUM_SEG; s++) native32_w9x_set_sel(SEL(s), 0, 0, 1);
    return (uint16_t)(SEL(RECOMP_NUM_SEG + 1) & ~7);
}

static DWORD WINAPI host_thread(LPVOID unused) { (void)unused; return (DWORD)host_main(); }

int main(int argc, char** argv) {
    DWORD code = 1;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    g_argc = argc; g_argv = argv;
    HANDLE t = CreateThread(NULL, 16u << 20, host_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) return 1;
    WaitForSingleObject(t, INFINITE);
    GetExitCodeThread(t, &code);
    return (int)code;
}
