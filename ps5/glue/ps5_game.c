/* What the pad needs to know from Behind Enemy Lines, and the one thing it asks the game to do: select the
 * next commando. It also fills in the two lines of text the game has (the name of a saved game and
 * of a player) from the on-screen keyboard. All addresses are comandos.exe's (the GOG release, the one that is lifted).
 *
 * The objects:
 *   engine  the game window, vtable 0x6FB01C. No global holds it, so it is taken from its own message handler
 *           (title.sh links with --wrap on the thunk the vtable points to).
 *   visor   [engine+0x95C], the in-mission interface; [visor+0x388] is the engine again.
 *             +0x320 knapsack, +0x334 crawl button, +0x348 top bar, +0x378 "nobody", +0x380 the selected one.
 *   faces   [[visor+0x348]+0x7C], the portraits at the top: +0x84 how many, +0x88 their names.
 *   text lines  saved game (vtable 0x6F4050): +0x28 text (20), +0x34 being edited, +0x38 cursor.
 *             player name (vtable 0x6F4300): +0x28 text, +0x2C its length, +0x30 being edited, +0x34 cursor.
 *           Their handler takes a character as itself, -0x1D as Enter and -1 as Esc.
 * Everything is checked before it is followed: the objects exist only during a mission.
 */
#include <stdint.h>
#include <stdio.h>
#include <SDL.h>
#include "recomp_types.h"
#include "win32hle.h"
#include "ps5_game.h"

#define G32(a) (*(volatile uint32_t *)(uintptr_t)(RECOMP_MEM_BASE + (uint32_t)(a)))
#define G8(a)  (*(volatile uint8_t *)(uintptr_t)(RECOMP_MEM_BASE + (uint32_t)(a)))

static uint32_t g_engine;
static int g_select;                    /* asked for by the pad, not done yet */
static uint32_t g_asked;

static int pointer(uint32_t p) { return p >= 0x10000u && p < 0x80000000u && !(p & 3); }

static uint32_t visor(void)
{
    uint32_t e = g_engine;
    if (!pointer(e) || G32(e) != 0x6FB01Cu) return 0;
    uint32_t v = G32(e + 0x95C);
    return pointer(v) && G32(v + 0x388) == e ? v : 0;
}

static uint32_t faces(uint32_t v)
{
    uint32_t bar = G32(v + 0x348);
    if (!pointer(bar) || G32(bar) != 0x6FB654u) return 0;
    uint32_t f = G32(bar + 0x7C);
    return pointer(f) && G32(f) == 0x6FB93Cu && G32(f + 0x84) <= 8 && pointer(G32(f + 0x88)) ? f : 0;
}

static uint32_t selected(uint32_t v)
{
    uint32_t s = G32(v + 0x380);
    return pointer(s) && s != G32(v + 0x378) ? s : 0;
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
        if (name && now && call(0x5E7580u, v, 1, &name) == now) at = i;
    }
    if (at < 0) at = dir > 0 ? n - 1 : 0;
    for (int step = 1; step <= n; step++) {
        uint32_t name = G32(names + 4 * (((at + dir * step) % n + n) % n));
        uint32_t who = name ? call(0x5E7580u, v, 1, &name) : 0;
        if (!who) continue;
        if (who == now) return;                  /* clicking the selected one again would deselect him */
        uint32_t args[2] = {name, 1};
        call(0x5E8030u, v, 2, args);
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
void __real_sub_0040D1E3(void);
void __wrap_sub_0040D1E3(void)
{
    if (g_engine != g_ecx) {
        g_engine = g_ecx;
        fprintf(stderr, "[pad] game window at %08X\n", (unsigned)g_engine);
    }
    run();                              /* before the message, as if this were a click that arrived first */
    __real_sub_0040D1E3();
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
    uint32_t crawl = G32(v + 0x334);
    return pointer(crawl) && G32(crawl + 0x3C) != 0;
}

uint32_t game_selected(void)
{
    uint32_t v = visor();
    return v ? selected(v) : 0;
}

int game_bag(char *keys, int max)
{
    uint32_t v = visor();
    uint32_t bag = v ? G32(v + 0x320) : 0;
    if (!pointer(bag)) return 0;
    uint32_t count = G32(bag + 0x11C);
    if (count > 40) return 0;
    int n = 0;
    for (uint32_t i = 0; i < count && n < max; i++) {
        uint32_t item = G32(bag + 0x7C + 4 * i);
        if (!pointer(item) || !G32(item + 0x14) || (!G32(item + 0x124) && !G32(item + 0x3C))) continue;
        char k = (char)G8(item + 0x128);
        if (k >= 'a' && k <= 'z') k -= 32;
        if (k < 'A' || k > 'Z') continue;
        int seen = 0;
        for (int j = 0; j < n; j++) seen |= keys[j] == k;
        if (!seen) keys[n++] = k;
    }
    return n;
}

/* ---- the two text lines ---- */
typedef struct { uint32_t vtable, handler, editing, cursor, max_at, max; } Line;
static const Line k_lines[2] = {{0x6F4050u, 0x5A5D00u, 0x34, 0x38, 0, 20},
                                {0x6F4300u, 0x5A76E0u, 0x30, 0x34, 0x2C, 0}};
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

/* The thunks the two vtables point to (title.sh --wraps them). */
void __real_sub_00409EAD(void);
void __wrap_sub_00409EAD(void) { line_message(&k_lines[0], __real_sub_00409EAD); }
void __real_sub_00402289(void);
void __wrap_sub_00402289(void) { line_message(&k_lines[1], __real_sub_00402289); }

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
    for (; *text; text++) send((unsigned char)*text);
    send(-0x1D);
}

/* ---- the screen size, kept ----
 * The game writes OUTPUT\COMANDO.CFG (with .SIZE [ .INITSIZE n ]) only as it quits from its own menu
 * (ClassEngineJuego's destructor), and on a console a game is closed from outside. So the file is written,
 * by the game's own writer, as soon as the screen size changes.
 *   engine juego  [+0x14E0] the settings; [0x7D0FA8] is the folder they are written in
 *   [0x7B72E4]    the screen: +0x2C its width, which the writer turns into INITSIZE
 * The writer knows 512, 640, 800 and 1024 and writes anything else as 640x480, and the widescreen size
 * (src/runtime/wide.c: 1280x720 in place of 1024x768) is anything else. It is shown 1024 while it writes, so
 * that the game's own quit and ours both keep the fourth size. */
static uint32_t g_juego, g_juego_vtable;

extern int g_wide_w;                                     /* src/runtime/wide.c */

/* The thunk to the settings writer (title.sh --wraps it). */
void __real_sub_00404999(void);
void __wrap_sub_00404999(void)
{
    uint32_t screen = G32(0x7B72E4u);
    uint32_t width = pointer(screen) ? G32(screen + 0x2C) : 0;
    int wide = g_wide_w && width == (uint32_t)g_wide_w;
    if (wide) G32(screen + 0x2C) = 1024;
    fprintf(stderr, "[pad] settings written, screen width %u\n", (unsigned)width);
    __real_sub_00404999();
    if (wide) G32(screen + 0x2C) = width;
}

/* A method of ClassEngineJuego that runs at start-up (title.sh --wraps its thunk). */
void __real_sub_0040ABC8(void);
void __wrap_sub_0040ABC8(void)
{
    g_juego = g_ecx;
    g_juego_vtable = pointer(g_juego) ? G32(g_juego) : 0;
    fprintf(stderr, "[pad] game engine at %08X\n", (unsigned)g_juego);
    __real_sub_0040ABC8();
}

static void keep_screen_size(void)
{
    static uint32_t width, next;
    if (SDL_GetTicks() < next) return;
    next = SDL_GetTicks() + 500;
    if (!pointer(g_juego) || G32(g_juego) != g_juego_vtable) return;
    uint32_t settings = G32(g_juego + 0x14E0), screen = G32(0x7B72E4u);
    if (!pointer(settings) || !pointer(screen)) return;
    uint32_t now = G32(screen + 0x2C), was = width;
    if (now != 512 && now != 640 && now != 800 && now != 1024 && now != (uint32_t)g_wide_w) return;
    width = now;
    if (!was || was == now) return;
    mach_enter();
    uint32_t esp = g_esp, path = esp - 600;
    g_esp = esp - 1024;                                  /* room for the path, below everything in use */
    int n = 0;
    for (; n < 480 && G8(0x7D0FA8u + n); n++) G8(path + n) = G8(0x7D0FA8u + n);
    for (const char *p = "COMANDO.CFG"; ; p++) {
        G8(path + n++) = (uint8_t)*p;
        if (!*p) break;
    }
    call(0x404999u, settings, 1, &path);
    g_esp = esp;
    mach_leave();
}
