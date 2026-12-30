/* What the pad needs to know from the game, and the one thing it asks the game to do: select the
 * next commando. It also fills in the game's text lines (the name of a saved game or
 * of a player, the mission password) from the on-screen keyboard. The addresses are of Commandos: Behind Enemy Lines. */
#include <stdint.h>
#include <stdio.h>
#include <SDL.h>
#include "recomp_types.h"
#include "win32hle.h"
#include "ps5_game.h"

#define G32(a) (*(volatile uint32_t *)(uintptr_t)(RECOMP_MEM_BASE + (uint32_t)(a)))
#define G8(a)  (*(volatile uint8_t *)(uintptr_t)(RECOMP_MEM_BASE + (uint32_t)(a)))

#define ENGINE_VT      0x6FB01Cu
#define V_ENGINE       0x388
#define V_BAG          0x320
#define V_CRAWL        0x334
#define V_TOPBAR       0x348
#define V_NOBODY       0x378
#define V_SELECTED     0x380
#define TOPBAR_VT      0x6FB654u
#define FACES_VT       0x6FB93Cu
#define FIND_COMMANDO  0x5E7580u
#define CLICK_COMMANDO 0x5E8030u
#define SAVE_LINE_VT   0x6F4050u
#define SAVE_LINE_FN   0x5A5D00u
#define USER_LINE_VT   0x6F4300u
#define USER_LINE_FN   0x5A76E0u
#define PASS_LINE_VT   0x6F42C0u
#define SCREEN         0x7B72E4u          /* the screen object, and its width */
#define SCREEN_W       0x2C
#define SETTINGS_DIR   0x7D0FA8u          /* the folder the settings are written in */
#define J_SETTINGS     0x14E0
#define WRITE_SETTINGS 0x404999u
/* the functions title.sh --wraps: keep its HOOKS list in step */
#define HOOK_WINDOW    0040D1E3
#define HOOK_SAVE_LINE 00409EAD
#define HOOK_USER_LINE 00402289
#define HOOK_JUEGO     0040ABC8
#define HOOK_WRITER    00404999

#define PASTE2(a, b) a##b
#define PASTE(a, b) PASTE2(a, b)
#define REAL(va) PASTE(__real_sub_, va)
#define WRAP(va) PASTE(__wrap_sub_, va)

static uint32_t g_engine;
static int g_select;                    /* asked for by the pad, not done yet */
static uint32_t g_asked;

static int pointer(uint32_t p) { return p >= 0x10000u && p < 0x80000000u && !(p & 3); }

static uint32_t visor(void)
{
    uint32_t e = g_engine;
    if (!pointer(e) || G32(e) != ENGINE_VT) return 0;
    uint32_t v = G32(e + 0x95C);
    return pointer(v) && G32(v + V_ENGINE) == e ? v : 0;
}

static uint32_t faces(uint32_t v)
{
    uint32_t bar = G32(v + V_TOPBAR);
    if (!pointer(bar) || G32(bar) != TOPBAR_VT) return 0;
    uint32_t f = G32(bar + 0x7C);
    return pointer(f) && G32(f) == FACES_VT && G32(f + 0x84) <= 8 && pointer(G32(f + 0x88)) ? f : 0;
}

static uint32_t selected(uint32_t v)
{
    uint32_t s = G32(v + V_SELECTED);
    return pointer(s) && s != G32(v + V_NOBODY) ? s : 0;
}

/* A thiscall into the game, on the game's thread. */
static uint32_t call(uint32_t va, uint32_t self, int n, const uint32_t *args)
{
    uint32_t ecx = g_ecx;
    g_ecx = self;
    uint32_t r = hle_call_guest(va, n, args);
    g_ecx = ecx;
    return r;
}

/* As a click on the next portrait does. */
static void do_select(int dir)
{
    uint32_t v = visor(), f = v ? faces(v) : 0;
    if (!f) return;
    int n = (int)G32(f + 0x84), at = -1;
    uint32_t names = G32(f + 0x88), now = selected(v);
    for (int i = 0; i < n && at < 0; i++) {
        uint32_t name = G32(names + 4 * i);
        if (name && now && call(FIND_COMMANDO, v, 1, &name) == now) at = i;
    }
    if (at < 0) at = dir > 0 ? n - 1 : 0;
    for (int step = 1; step <= n; step++) {
        uint32_t name = G32(names + 4 * (((at + dir * step) % n + n) % n));
        uint32_t who = name ? call(FIND_COMMANDO, v, 1, &name) : 0;
        if (!who) continue;
        if (who == now) return;                  /* clicking the selected one again would deselect him */
        uint32_t args[2] = {name, 1};
        call(CLICK_COMMANDO, v, 2, args);
        return;
    }
}

static void run(void)
{
    static int inside;
    if (inside || !g_select) return;
    inside = 1;
    int dir = g_select;
    g_select = 0;
    do_select(dir);
    inside = 0;
}

/* The engine window's message handler. */
void REAL(HOOK_WINDOW)(void);
void WRAP(HOOK_WINDOW)(void)
{
    if (g_engine != g_ecx) {
        g_engine = g_ecx;
        fprintf(stderr, "[pad] game window at %08X\n", (unsigned)g_engine);
    }
    run();                              /* before the message, as if this were a click that arrived first */
    REAL(HOOK_WINDOW)();
}

static void keep_screen_size(void);

void game_tick(void)
{
    keep_screen_size();
    /* Should the window get no message for a while, do it from the message pump. */
    if (g_select && SDL_GetTicks() - g_asked > 200) {
        mach_enter();
        run();
        mach_leave();
    }
}

int game_select(int dir)
{
    uint32_t v = visor();
    if (!v || !faces(v)) return 0;
    g_select = dir, g_asked = SDL_GetTicks();
    return 1;
}

int game_crawling_allowed(void)
{
    uint32_t v = visor();
    if (!v) return -1;
    uint32_t crawl = G32(v + V_CRAWL);
    return pointer(crawl) && G32(crawl + 0x3C) != 0;
}

uint32_t game_selected(void)
{
    uint32_t v = visor();
    return v ? selected(v) : 0;
}

static void add_key(char *keys, int *n, int max, char k)
{
    if (k >= 'a' && k <= 'z') k -= 32;
    if (k < 'A' || k > 'Z' || *n >= max) return;
    for (int i = 0; i < *n; i++)
        if (keys[i] == k) return;
    keys[(*n)++] = k;
}

int game_bag(char *keys, int max)
{
    uint32_t v = visor();
    uint32_t bag = v ? G32(v + V_BAG) : 0;
    if (!pointer(bag)) return 0;
    uint32_t count = G32(bag + 0x11C);
    if (count > 40) return 0;
    int n = 0;
    for (uint32_t i = 0; i < count && n < max; i++) {
        uint32_t item = G32(bag + 0x7C + 4 * i);
        if (!pointer(item) || !G32(item + 0x14) || (!G32(item + 0x124) && !G32(item + 0x3C))) continue;
        char k = (char)G8(item + 0x128);
        add_key(keys, &n, max, k);
    }
    return n;
}

/* ---- the text lines: saved game, player, mission password ---- */
typedef struct { uint32_t vtable, handler, editing, cursor, max_at, max; } Line;
static const Line k_lines[3] = {{SAVE_LINE_VT, SAVE_LINE_FN, 0x34, 0x38, 0, 20},
                                {USER_LINE_VT, USER_LINE_FN, 0x30, 0x34, 0x2C, 0},
                                {PASS_LINE_VT, USER_LINE_FN, 0x30, 0x34, 0x2C, 0}};  /* shares the player's handler */
static uint32_t g_line;
static const Line *g_kind;
static int g_line_opened;

static int editing(void)
{
    return pointer(g_line) && G32(g_line) == g_kind->vtable && G32(g_line + g_kind->editing) != 0;
}

/* A message to a text line: when it starts an edit, remember the line. */
static void line_message(const Line *kind, void (*handler)(void))
{
    uint32_t line = g_ecx;
    int was = pointer(line) && G32(line + kind->editing) != 0;
    handler();
    if (!was && pointer(line) && G32(line) == kind->vtable && G32(line + kind->editing)) {
        g_line = line, g_kind = kind, g_line_opened = 1;
        fprintf(stderr, "[pad] text line at %08X is being edited\n", (unsigned)line);
    }
}

/* What the two vtables point to (title.sh --wraps them). */
void REAL(HOOK_SAVE_LINE)(void);
void WRAP(HOOK_SAVE_LINE)(void) { line_message(&k_lines[0], REAL(HOOK_SAVE_LINE)); }
void REAL(HOOK_USER_LINE)(void);
void WRAP(HOOK_USER_LINE)(void)
{
    int password = pointer(g_ecx) && G32(g_ecx) == PASS_LINE_VT;
    line_message(&k_lines[password ? 2 : 1], REAL(HOOK_USER_LINE));
}

static int line_max(void)
{
    uint32_t n = g_kind->max_at ? G32(g_line + g_kind->max_at) : g_kind->max;
    return n > 0 && n <= 60 ? (int)n : 20;
}

int game_text_opened(char *text, int capacity, int *max)
{
    if (!g_line_opened) return 0;
    g_line_opened = 0;
    if (!editing() || !pointer(G32(g_line + 0x28) & ~3u)) return 0;
    *max = line_max();
    uint32_t from = G32(g_line + 0x28);
    int n = 0;
    while (n < *max && n < capacity - 1 && G8(from + n)) text[n] = (char)G8(from + n), n++;
    text[n] = 0;
    if (g_kind == &k_lines[2] && text[0] == '-') text[0] = 0;   /* the empty password's dashes */
    return 1;
}

int game_text_editing(void) { return g_kind && editing(); }

static void send(int code)
{
    uint32_t arg = (uint32_t)code;
    call(g_kind->handler, g_line, 1, &arg);
}

/* The keyboard closed: the text replaces the line's and is entered as with Enter, or NULL: as with Esc. */
void game_text_done(const char *text)
{
    if (!game_text_editing()) return;
    if (!text) {
        send(-1);
        return;
    }
    G8(G32(g_line + 0x28)) = 0;
    G32(g_line + g_kind->cursor) = 0;
    for (; *text; text++) {
        int c = (unsigned char)*text;                        /* the passwords are capitals */
        send(g_kind == &k_lines[2] && c >= 'a' && c <= 'z' ? c - 32 : c);
    }
    send(-0x1D);
}

/* ---- the screen size, kept ----
 * The game writes OUTPUT\COMANDO.CFG (with .SIZE [ .INITSIZE n ]) only as it quits from its own menu
 * (ClassEngineJuego's destructor), and on a console a game is closed from outside. So the file is written,
 * by the game's own writer, as soon as the screen size changes.
 *   engine juego  [+J_SETTINGS] the settings; SETTINGS_DIR is the folder they are written in
 *   [SCREEN]      the screen: +SCREEN_W its width, which the writer turns into INITSIZE
 * The writer knows 512, 640, 800 and 1024 and writes anything else as 640x480, and the widescreen size
 * (src/runtime/wide.c: 1280x720 in place of 1024x768) is anything else. It is shown 1024 while it writes, so
 * that the game's own quit and ours both keep the fourth size. */
static uint32_t g_juego, g_juego_vtable;

extern int g_wide_w;                                     /* src/runtime/wide.c */

/* The settings writer, or the thunk to it (title.sh --wraps it). */
void REAL(HOOK_WRITER)(void);
void WRAP(HOOK_WRITER)(void)
{
    uint32_t screen = G32(SCREEN);
    uint32_t width = pointer(screen) ? G32(screen + SCREEN_W) : 0;
    int wide = g_wide_w && width == (uint32_t)g_wide_w;
    if (wide) G32(screen + SCREEN_W) = 1024;
    fprintf(stderr, "[pad] settings written, screen width %u\n", (unsigned)width);
    REAL(HOOK_WRITER)();
    if (wide) G32(screen + SCREEN_W) = width;
}

/* A method of ClassEngineJuego that runs at start-up (title.sh --wraps it). */
void REAL(HOOK_JUEGO)(void);
void WRAP(HOOK_JUEGO)(void)
{
    g_juego = g_ecx;
    g_juego_vtable = pointer(g_juego) ? G32(g_juego) : 0;
    fprintf(stderr, "[pad] game engine at %08X\n", (unsigned)g_juego);
    REAL(HOOK_JUEGO)();
}

static void keep_screen_size(void)
{
    static uint32_t width, next;
    if (SDL_GetTicks() < next) return;
    next = SDL_GetTicks() + 500;
    if (!pointer(g_juego) || G32(g_juego) != g_juego_vtable) return;
    uint32_t settings = G32(g_juego + J_SETTINGS), screen = G32(SCREEN);
    if (!pointer(settings) || !pointer(screen)) return;
    uint32_t now = G32(screen + SCREEN_W), was = width;
    if (now != 512 && now != 640 && now != 800 && now != 1024 && now != (uint32_t)g_wide_w) return;
    width = now;
    if (!was || was == now) return;
    mach_enter();
    uint32_t esp = g_esp, path = esp - 600;
    g_esp = esp - 1024;                                  /* room for the path, below everything in use */
    int n = 0;
    for (; n < 480 && G8(SETTINGS_DIR + n); n++) G8(path + n) = G8(SETTINGS_DIR + n);
    for (const char *p = "COMANDO.CFG"; ; p++) {
        G8(path + n++) = (uint8_t)*p;
        if (!*p) break;
    }
    call(WRITE_SETTINGS, settings, 1, &path);
    g_esp = esp;
    mach_leave();
}
