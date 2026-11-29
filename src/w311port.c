/*
 * w311port: Windows 3.11 on pcrecomp's portable Win16 host (runtime/win16/identity/host.c,
 * RECOMP_W16_BASED): the same boot as w311host.c with no Windows underneath, for the 3DS
 * and for a PC build of it (w311p.exe, headless), which is how it is tested.
 *
 *   w311p [--root DIR] [--sys DIR] [--arena MB] [--secs N]
 *     --root  the guest's C:\ (work/root, as w311host builds it; default "root")
 *     --sys   where KRNL386.EXE and VGA.DRV are read from (default "sys")
 *   W16_SHOT, W16_SHOT_OUT, W16_INPUT, W16_TRACE as for w311host (drv16.c, identity.c).
 *
 * On a 3DS everything lives in sdmc:/3ds/win311/ (root/, sys/, mem_image.bin; args.txt gives
 * a command line, KEY=VALUE words set the environment); the desktop is 640x480, the whole
 * of it halved on the bottom screen (the stylus is the mouse) and 1:1 around the pointer on
 * the top screen.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "cpu.h"
#include "mem_layout.h"

void w16_host_init(uint32_t size, const char *root);
uint32_t w16_host_alloc(uint32_t n);
uint32_t w16_host_ms(void);
void native32_w9x_ldt(uint16_t alias_sel, uint32_t *ldt_base);
void native32_w9x_set_sel(uint16_t sel, uint32_t base, uint32_t limit, int code);
uint16_t native32_w9x_alloc_sel(uint32_t base, uint32_t limit);
uint8_t *native32_w9x_desc(uint16_t sel);
uint32_t w16_real_base(void);
void w16_drv_write(const char *sysdir);
void w16_drv_resources(const char *drv, const char *path);
int w16_call(CPU *);
const uint16_t *drv16_fb(int *w, int *h);
void drv16_mouse(int x, int y, int buttons);
void drv16_key(unsigned vk, int down);
extern int g_drv_win31;
extern int16_t g_cur_x, g_cur_y;

#define SEL(n) ((uint16_t)(((n) << 3) | 7))

static const char *g_root = "root", *g_sys = "sys", *g_image = "mem_image.bin";
static double g_secs;
static uint32_t g_t0;

/* Win16 identity: segment n is selector SEL(n); stamp them before anything else
 * allocates, the LDT alias past them. */
static uint16_t reserve_sels(void) {
    for (int s = 1; s <= RECOMP_NUM_SEG; s++) native32_w9x_set_sel(SEL(s), 0, 0, 1);
    return (uint16_t)(SEL(RECOMP_NUM_SEG + 1) & ~7);
}

/* SYSTEM.INI and WIN.INI as w311host writes them, and the stand-in drivers. */
static void build_root(void) {
    char p[600];
    snprintf(p, sizeof p, "%s/VGA.DRV", g_sys);
    w16_drv_resources("DISPLAY", p);
    g_drv_win31 = 1;
    snprintf(p, sizeof p, "%s/WINDOWS/SYSTEM", g_root);
    w16_drv_write(p);
    snprintf(p, sizeof p, "%s/WINDOWS/SYSTEM.INI", g_root);
    FILE *ini = fopen(p, "w");
    if (ini) {
        fputs("[boot]\nsystem.drv=system.drv\nkeyboard.drv=keyboard.drv\nmouse.drv=mouse.drv\n"
              "display.drv=display.drv\ncomm.drv=comm.drv\nsound.drv=sound.drv\nlanguage.dll=\n"
              "fonts.fon=vgasys.fon\nfixedfon.fon=vgafix.fon\noemfonts.fon=vgaoem.fon\n"
              "386grabber=\n286grabber=\nnetwork.drv=\n", ini);
        fprintf(ini, "shell=%s\n", getenv("W311_SHELL") ? getenv("W311_SHELL") : "progman.exe");
        fputs("\n[boot.description]\ndisplay.drv=pcrecomp host display\n\n[keyboard]\ntype=4\nsubtype=0\n\n[386Enh]\n\n[standard]\n", ini);
        fclose(ini);
    }
    snprintf(p, sizeof p, "%s/WINDOWS/WIN.INI", g_root);
    if (!(ini = fopen(p, "r")) && (ini = fopen(p, "w"))) {
        fputs("[windows]\nload=\nrun=\nBeep=no\nSpooler=no\nNullPort=None\nDoubleClickSpeed=452\n"
              "[Desktop]\nPattern=(None)\nTileWallpaper=0\nWallpaper=(None)\n"
              "[fonts]\nMS Sans Serif 8,10,12,14,18,24 (VGA res)=SSERIFE.FON\n"
              "Courier 10,12,15 (VGA res)=COURE.FON\nMS Serif 8,10,12,14,18,24 (VGA res)=SERIFE.FON\n"
              "Small Fonts (VGA res)=SMALLE.FON\nSymbol 8,10,12,14,18,24 (VGA res)=SYMBOLE.FON\n", ini);
    }
    if (ini) fclose(ini);
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* KRNL386's BootStrap, entered the way its MZ stub enters it after DOS EXEC (w311host.c). */
static int boot(void) {
    FILE *f = fopen(g_image, "rb");
    if (!f) { fprintf(stderr, "[w311] no %s\n", g_image); return 1; }
    uint32_t img = w16_host_alloc(RECOMP_IMAGE_SIZE + 0x10000);
    size_t n = fread(W16_P(img), 1, RECOMP_IMAGE_SIZE, f);
    fclose(f);
    if (n != RECOMP_IMAGE_SIZE) { fprintf(stderr, "[w311] image: %u bytes\n", (unsigned)n); return 1; }
    for (int s = 1; s <= RECOMP_NUM_SEG; s++) native32_w9x_set_sel(SEL(s), img + SEG_SEGMENT_BASE[s], 0xFFFF, 1);
    fprintf(stderr, "[w311] %u segments at %08X, selectors %04X..%04X\n", RECOMP_NUM_SEG, img, SEL(1), SEL(RECOMP_NUM_SEG));

    const RecompModule *km = &RECOMP_MODULES[0];
    CPU r; memset(&r, 0, sizeof r);
    r.cs = SEL(km->cs); r.ip = km->ip;
    r.ds = r.di = SEL(km->dgroup);
    uint32_t rm = w16_real_base();
    uint8_t *rmp = (uint8_t *)W16_P(rm);
    enum { W16_PSP = 0x1000 };   /* identity.c W16_PSP_PARA */
    uint8_t *psp = rmp + W16_PSP * 16;
    psp[0] = 0xCD; psp[1] = 0x20;
    psp[0x80] = 0; psp[0x81] = 0x0D;
    static const char env[] = "PATH=C:\\WINDOWS;C:\\WINDOWS\\SYSTEM\0TEMP=C:\\WINDOWS\\TEMP\0windir=C:\\WINDOWS\0\0\1\0C:\\WINDOWS\\SYSTEM\\KRNL386.EXE";
    memcpy(rmp + 0xA0000, env, sizeof env);
    psp[0x2C] = 0x00; psp[0x2D] = 0xA0;
    psp[2] = 0x00; psp[3] = 0xA0;
    char kp[600];
    snprintf(kp, sizeof kp, "%s/KRNL386.EXE", g_sys);
    if (!(f = fopen(kp, "rb"))) { fprintf(stderr, "[w311] no %s\n", kp); return 1; }
    uint8_t mzb[12];
    if (fread(mzb, 1, 12, f) != 12) return 1;
    uint16_t mz[6];
    for (int i = 0; i < 6; i++) mz[i] = rd16(mzb + 2 * i);
    uint32_t isz = (mz[2] - (mz[1] ? 1u : 0u)) * 512u + mz[1] - mz[4] * 16u;
    uint16_t lp = (uint16_t)(0xA000 - (isz + 15) / 16);
    fseek(f, mz[4] * 16u, SEEK_SET);
    if (fread(rmp + lp * 16u, 1, isz, f) != isz) return 1;
    uint8_t h[0x40], nb[2];
    fseek(f, 0x3C, SEEK_SET); if (fread(nb, 1, 2, f) != 2) return 1;
    uint16_t ne = rd16(nb);
    fseek(f, ne, SEEK_SET); if (fread(h, 1, sizeof h, f) != sizeof h) return 1;
    uint16_t st = rd16(h + 0x22), al = rd16(h + 0x32), nseg = rd16(h + 0x1C);
    for (int s = 1; s <= nseg; s++) {
        uint8_t e[8];
        fseek(f, ne + st + (s - 1) * 8, SEEK_SET); if (fread(e, 1, 8, f) != 8) return 1;
        uint32_t at = rm + lp * 16u + ((uint32_t)rd16(e) << al) - mz[4] * 16u;
        native32_w9x_set_sel(SEL(s), at, 0xFFFF, 1);
    }
    {   /* THHOOK (export 332): where identity.c finds KERNEL's selector table */
        extern uint16_t g_w16_thhook, g_w16_kdgofs;
        g_w16_kdgofs = 0x30;   /* seg 1: mov ds, cs:[30h] */
        uint16_t et = rd16(h + 4), el = rd16(h + 6), ord = 1;
        uint8_t *t = malloc(el);
        fseek(f, ne + et, SEEK_SET); if (fread(t, 1, el, f) != el) return 1;
        for (uint16_t i = 0; i + 2 <= el && t[i]; ) {
            uint8_t cnt = t[i], ty = t[i + 1]; i += 2;
            if (!ty) { ord += cnt; continue; }
            for (int k = 0; k < cnt; k++, ord++) {
                uint16_t off = ty == 0xFF ? rd16(t + i + 4) : rd16(t + i + 1);
                if (ord == 332) g_w16_thhook = off;
                i += ty == 0xFF ? 6 : 3;
            }
        }
        free(t);
        fprintf(stderr, "[w311] THHOOK at DGROUP:%04X\n", g_w16_thhook);
    }
    fclose(f);
    r.ax = 0x4B4F; r.es = W16_PSP;
    r.ss = native32_w9x_alloc_sel(rm + lp * 16u, 0xFFFF); r.sp = (uint16_t)(ne - mz[4] * 16u + 4);
    { extern int g_w16_call_keep; g_w16_call_keep = 1; }
    native32_w9x_desc(r.ss)[6] &= (uint8_t)~0x40;
    r.si = (uint16_t)(ne - mz[4] * 16u); r.cx = (uint16_t)(r.si + 0x200); r.bx = (uint16_t)(al - 4);
    fprintf(stderr, "[w311] KRNL386 BootStrap %04X:%04X ds %04X ss %04X:%04X\n", r.cs, r.ip, r.ds, r.ss, r.sp);
    int ran = w16_call(&r);
    fprintf(stderr, "[w311] BootStrap returned ran=%d ax=%04X\n", ran, r.ax);
    return 0;
}

/* ---- the platform: w16_platform_idle, called whenever the guest idles ---- */
#ifdef __3DS__
#include <3ds.h>
#include <unistd.h>
/* The boot task runs on the main thread: lifted loops that span functions recurse (identity.c) */
u32 __stacksize__ = 8u << 20;
static int g_px = 320, g_py = 240, g_btn;    /* the pointer, desktop pixels */
static uint32_t g_last_show;
static void show(void) {
    int w, h;
    const uint16_t *fb = drv16_fb(&w, &h);
    /* bottom: the whole desktop halved (2x2 averaged), 320x240 */
    uint16_t *bot = (uint16_t *)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    for (int y = 0; y < 240 && y * 2 + 1 < h; y++) {
        const uint16_t *r0 = fb + (y * 2) * w, *r1 = r0 + w;
        for (int x = 0; x < 320 && x * 2 + 1 < w; x++) {
            uint32_t a = r0[2 * x], b = r0[2 * x + 1], c = r1[2 * x], d = r1[2 * x + 1];
            uint32_t rb = ((a & 0xF81F) + (b & 0xF81F) + (c & 0xF81F) + (d & 0xF81F)) >> 2 & 0xF81F;
            uint32_t g = ((a & 0x07E0) + (b & 0x07E0) + (c & 0x07E0) + (d & 0x07E0)) >> 2 & 0x07E0;
            bot[x * 240 + 239 - y] = (uint16_t)(rb | g);
        }
    }
    /* the pointer on the bottom: a small cross */
    for (int k = -3; k <= 3; k++) {
        int bx = g_px / 2 + k, by = g_py / 2;
        if (bx >= 0 && bx < 320) bot[bx * 240 + 239 - by] = 0xF800;
        bx = g_px / 2; by = g_py / 2 + k;
        if (by >= 0 && by < 240) bot[bx * 240 + 239 - by] = 0xF800;
    }
    /* top: 400x240 of the desktop around the pointer, 1:1, with the arrow drawn */
    int ox = g_px - 200, oy = g_py - 120;
    if (ox < 0) ox = 0;
    if (ox > w - 400) ox = w - 400;
    if (oy < 0) oy = 0;
    if (oy > h - 240) oy = h - 240;
    uint16_t *top = (uint16_t *)gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    for (int y = 0; y < 240; y++) {
        const uint16_t *row = fb + (oy + y) * w + ox;
        uint16_t *o = top + 239 - y;
        for (int x = 0; x < 400; x++, o += 240) *o = row[x];
    }
    static const char *arrow[] = { "X", "XX", "X.X", "X..X", "X...X", "X....X", "X.....X", "X..XXXX", "X.X", "XX", "X" };
    for (int y = 0; y < 11; y++)
        for (int x = 0; arrow[y][x]; x++) {
            int tx = g_px - ox + x, ty = g_py - oy + y;
            if (tx >= 0 && tx < 400 && ty >= 0 && ty < 240) top[tx * 240 + 239 - ty] = arrow[y][x] == 'X' ? 0x0000 : 0xFFFF;
        }
    {   /* W311_SCREENS=T: at T seconds, both screens as they are shown, into screens.bmp (top over bottom) */
        static double at = -2;
        if (at == -2) at = getenv("W311_SCREENS") ? atof(getenv("W311_SCREENS")) : -1;
        if (at >= 0 && w16_host_ms() - g_t0 >= at * 1000) {
            at = -1;
            FILE *f = fopen("screens.bmp", "wb");
            uint8_t hd[54] = { 'B', 'M' };
            *(uint32_t *)(hd + 2) = 54 + 400 * 480 * 3; *(uint32_t *)(hd + 10) = 54; *(uint32_t *)(hd + 14) = 40;
            *(int32_t *)(hd + 18) = 400; *(int32_t *)(hd + 22) = -480; *(uint16_t *)(hd + 26) = 1; *(uint16_t *)(hd + 28) = 24;
            fwrite(hd, 1, 54, f);
            static uint8_t line[400 * 3];
            for (int y = 0; y < 480; y++) {
                for (int x = 0; x < 400; x++) {
                    uint16_t p = 0;
                    if (y < 240) p = top[x * 240 + 239 - y];
                    else if (x >= 40 && x < 360) p = bot[(x - 40) * 240 + 239 - (y - 240)];
                    line[3 * x] = (uint8_t)((p & 31) << 3); line[3 * x + 1] = (uint8_t)((p >> 5 & 63) << 2); line[3 * x + 2] = (uint8_t)((p >> 11) << 3);
                }
                fwrite(line, 1, sizeof line, f);
            }
            fclose(f);
        }
    }
    gfxFlushBuffers();
    gfxSwapBuffers();
}
void w16_platform_idle(void) {
    if (!aptMainLoop()) exit(0);
    hidScanInput();
    u32 held = hidKeysHeld(), down = hidKeysDown();
    if ((held & KEY_SELECT) && (held & KEY_START)) exit(0);
    int w, h;
    drv16_fb(&w, &h);
    int btn = 0;
    if (held & KEY_TOUCH) {   /* the stylus: the pointer goes there; L held makes it the right button */
        touchPosition t; hidTouchRead(&t);
        g_px = t.px * 2; g_py = t.py * 2;
        btn = (held & KEY_L) ? 2 : 1;
    }
    circlePosition c; hidCircleRead(&c);
    if (c.dx > 20 || c.dx < -20) g_px += c.dx / 16;
    if (c.dy > 20 || c.dy < -20) g_py -= c.dy / 16;
    if (held & KEY_DLEFT) g_px--;
    if (held & KEY_DRIGHT) g_px++;
    if (held & KEY_DUP) g_py--;
    if (held & KEY_DDOWN) g_py++;
    if (g_px < 0) g_px = 0;
    if (g_px >= w) g_px = w - 1;
    if (g_py < 0) g_py = 0;
    if (g_py >= h) g_py = h - 1;
    if (held & KEY_A) btn |= 1;
    if (held & KEY_B) btn |= 2;
    drv16_mouse(g_px, g_py, btn);
    if (down & KEY_START) { drv16_key(0x0D, 1); drv16_key(0x0D, 0); }
    if (down & KEY_Y) { drv16_key(0x1B, 1); drv16_key(0x1B, 0); }
    if (down & KEY_X) {   /* type: the system keyboard, each character as its key */
        static SwkbdState kb; char text[128] = "";
        swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, sizeof text - 1);
        if (swkbdInputText(&kb, text, sizeof text) == SWKBD_BUTTON_CONFIRM) {
            void drv16_type(const char *s);
            drv16_type(text);
        }
    }
    uint32_t now = w16_host_ms();
    static uint32_t idles, shows, tlog;
    idles++;
    if (now - g_last_show >= 33) { g_last_show = now; show(); shows++; }
    if (now - tlog >= 5000) { fprintf(stderr, "[3ds] %u idles, %u frames in 5 s\n", idles, shows); idles = shows = 0; tlog = now; }
    else svcSleepThread(1000000);
    if (g_secs > 0 && now - g_t0 > g_secs * 1000) exit(0);
}
#elif defined(W311_SDL)
/* A window (SDL2): the desktop scaled to fit, the mouse and keyboard as the guest's.
 * SDL_VIDEODRIVER=dummy runs it with no window (tests, W16_SHOT). */
#include <SDL.h>
static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;
static int g_btn;
static unsigned sdl_vk(SDL_Keycode k) {
    if (k >= 'a' && k <= 'z') return (unsigned)(k - 32);
    if ((k >= '0' && k <= '9') || k == ' ') return (unsigned)k;
    if (k >= SDLK_F1 && k <= SDLK_F12) return 0x70 + (unsigned)(k - SDLK_F1);
    switch (k) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return 0x0D;
    case SDLK_ESCAPE: return 0x1B;    case SDLK_BACKSPACE: return 0x08; case SDLK_TAB: return 0x09;
    case SDLK_LSHIFT: case SDLK_RSHIFT: return 0x10;
    case SDLK_LCTRL: case SDLK_RCTRL: return 0x11;
    case SDLK_LALT: case SDLK_RALT: return 0x12;
    case SDLK_LEFT: return 0x25; case SDLK_UP: return 0x26; case SDLK_RIGHT: return 0x27; case SDLK_DOWN: return 0x28;
    case SDLK_HOME: return 0x24; case SDLK_END: return 0x23; case SDLK_PAGEUP: return 0x21; case SDLK_PAGEDOWN: return 0x22;
    case SDLK_INSERT: return 0x2D; case SDLK_DELETE: return 0x2E;
    case ';': return 0xBA; case '=': return 0xBB; case ',': return 0xBC; case '-': return 0xBD; case '.': return 0xBE;
    case '/': return 0xBF; case '`': return 0xC0; case '[': return 0xDB; case '\\': return 0xDC; case ']': return 0xDD;
    case '\'': return 0xDE;
    }
    return 0;
}
static void sdl_open(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "[w311] SDL: %s\n", SDL_GetError()); exit(1); }
    int w, h;
    drv16_fb(&w, &h);
    g_win = SDL_CreateWindow("Windows 3.11 (recomp)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w * 2 > 1280 ? w : w * 2, w * 2 > 1280 ? h : h * 2, SDL_WINDOW_RESIZABLE);
    g_ren = SDL_CreateRenderer(g_win, -1, 0);
    if (!g_win || !g_ren) { fprintf(stderr, "[w311] SDL: %s\n", SDL_GetError()); exit(1); }
    SDL_RenderSetLogicalSize(g_ren, w, h);   /* mouse events come back in desktop pixels */
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, w, h);
}
void w16_platform_idle(void) {
    if (!g_win) sdl_open();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: exit(0);
        case SDL_MOUSEMOTION: drv16_mouse(e.motion.x, e.motion.y, g_btn); break;
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
            int b = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 0;
            g_btn = e.type == SDL_MOUSEBUTTONDOWN ? g_btn | b : g_btn & ~b;
            drv16_mouse(e.button.x, e.button.y, g_btn);
            break;
        }
        case SDL_KEYDOWN: case SDL_KEYUP: {
            unsigned vk = sdl_vk(e.key.keysym.sym);
            if (vk) drv16_key(vk, e.type == SDL_KEYDOWN);
            break;
        }
        }
    }
    static uint32_t last;
    uint32_t now = w16_host_ms();
    if (now - last >= 16) {
        last = now;
        int w, h;
        const uint16_t *fb = drv16_fb(&w, &h);
        SDL_UpdateTexture(g_tex, NULL, fb, w * 2);
        SDL_RenderClear(g_ren);
        SDL_RenderCopy(g_ren, g_tex, NULL, NULL);
        SDL_RenderPresent(g_ren);
    }
    SDL_Delay(1);
    if (g_secs > 0 && now - g_t0 > g_secs * 1000) { fprintf(stderr, "[w311] %g s: done\n", g_secs); fflush(stderr); exit(0); }
}
#else
#ifdef _WIN32
#include <windows.h>
#endif
void w16_platform_idle(void) {
#ifdef _WIN32
    Sleep(1);
#endif
    if (g_secs > 0 && w16_host_ms() - g_t0 > g_secs * 1000) { fprintf(stderr, "[w311] %g s: done\n", g_secs); fflush(stderr); exit(0); }
}
#endif

int main(int argc, char **argv) {
    uint32_t arena_mb = 64;
#ifdef __3DS__
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    osSetSpeedupEnable(true);
    chdir("sdmc:/3ds/win311/");
    freopen("log.txt", "w", stderr);
    setvbuf(stderr, NULL, _IONBF, 0);
    arena_mb = 40;
    static char argbuf[4096], *av[64];
    FILE *af = fopen("args.txt", "r");
    if (af) {   /* a command line; KEY=VALUE words set the environment */
        argbuf[fread(argbuf, 1, sizeof argbuf - 1, af)] = 0;
        fclose(af);
        av[0] = "w311"; argc = 1;
        for (char *t = strtok(argbuf, " \t\r\n"); t && argc < 63; t = strtok(NULL, " \t\r\n")) {
            char *eq = strchr(t, '=');
            if (eq && t[0] != '-') {   /* '~' is a space in a value (W16_INPUT=click~467,125@16) */
                *eq = 0;
                for (char *q = eq + 1; *q; q++) if (*q == '~') *q = ' ';
                setenv(t, eq + 1, 1);
            }
            else av[argc++] = t;
        }
        argv = av;
    }
#endif
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--root") && i + 1 < argc) g_root = argv[++i];
        else if (!strcmp(argv[i], "--sys") && i + 1 < argc) g_sys = argv[++i];
        else if (!strcmp(argv[i], "--image") && i + 1 < argc) g_image = argv[++i];
        else if (!strcmp(argv[i], "--arena") && i + 1 < argc) arena_mb = (uint32_t)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--secs") && i + 1 < argc) g_secs = atof(argv[++i]);
        else { fprintf(stderr, "w311: unknown option %s\n", argv[i]); return 2; }
    }
    g_t0 = w16_host_ms();
    w16_host_init(arena_mb << 20, g_root);
    w16_real_base();
    build_root();
    uint32_t ldt;
    native32_w9x_ldt(reserve_sels(), &ldt);
    int rc = boot();
#ifdef __3DS__
    gfxExit();
#endif
    return rc;
}
