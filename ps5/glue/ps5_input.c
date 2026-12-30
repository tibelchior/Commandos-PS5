/* The pad and a USB mouse and keyboard, handed to the runtime as SDL events. Called once per pump on the window's
 * thread (win32hle/screen.c). USB library loading and data layouts as in UT2004-PS5 (after PS5_Quake3e, MIT,
 * Copyright (C) 2026 Mihawk). Create data/no-kbm to leave the USB devices alone.
 *
 * Pad: left stick pointer, right stick scroll the map, Cross left click, Circle right click (held and moved:
 * a box that selects the men inside it),
 * Triangle stand up or crawl, Square the next thing in the knapsack, L2/R2 previous/next commando,
 * D-pad up H (hand), down X (knife), right the pistol (G; BCD: Q), left the man's own speciality (rifle, uniform, decoy ...),
 * L1 held Ctrl (fire from a vehicle), R1 held Shift (enemy's view), L3/R3 zoom in/out,
 * Options Esc, touchpad click F10 (picture settings).
 * With L1 held: Options quick save, touchpad quick load, R2 game speed, D-pad left F1, right Tab.
 * Clicking a name line (saved game, player) with Cross opens the on-screen keyboard (ps5_keyboard.cpp).
 * L3+R3 together: performance panel. The USB keyboard and mouse are the game's own controls.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <SDL.h>
#include <stdlib.h>
#include "perf_panel.h"
#include "ps5_game.h"

int ut_ps5_kb_active(void);                                    /* ps5_keyboard.cpp */
void ut_ps5_kb_open(const char *initial, unsigned max_chars);
int ut_ps5_kb_button(int button);
void ut_ps5_kb_axis(int axis, int value);
int ut_ps5_kb_result(char *out, int capacity);

int sceUserServiceInitialize(const void *params);
int sceUserServiceGetInitialUser(int32_t *user_id);
int scePadInit(void);
int scePadOpen(int32_t user, int32_t type, int32_t index, const void *params);
int scePadGetHandle(int32_t user, int32_t type, int32_t index);
int scePadRead(int32_t handle, void *samples, int32_t capacity);
int sceKernelLoadStartModule(const char *path, size_t argc, const void *argv, uint32_t flags, void *opt, int *res);
const char *sceKernelGetFsSandboxRandomWord(void);
int sceMouseInit(void);
int sceMouseOpen(int32_t user, int32_t type, int32_t index, const void *params);
int sceMouseRead(int32_t handle, void *samples, int32_t capacity);
int sceKeyboardInit(void);
int sceKeyboardOpen(int32_t user, int32_t type, int32_t index, const void *params);
int sceKeyboardRead(int32_t handle, void *samples, int32_t capacity);
const char *ut_ps5_data_dir(void);
static void frame_rate(int next);
int hle_screen_relative(void);

typedef struct { uint32_t buttons; uint8_t lx, ly, rx, ry, l2, r2, reserved[66]; int32_t connected;
                 uint64_t us; uint8_t extension[16], connected_count, remaining[15]; } PadSample;
_Static_assert(sizeof(PadSample) == 120, "the console's pad samples are 120 bytes");
typedef struct { uint64_t us; uint8_t connected, pad[3]; uint32_t buttons; int32_t x, y, wheel, tilt; uint8_t r[8]; } MouseSample;
_Static_assert(sizeof(MouseSample) == 40, "mouse readings are 40 bytes");
typedef struct { uint64_t us; uint8_t unknown[8], connected, pad[3]; uint32_t count, unknown2, modifiers; uint16_t usages[16]; } KeySample;
_Static_assert(sizeof(KeySample) == 64, "keyboard readings are 64 bytes");

enum { L3 = 0x2, R3 = 0x4, OPTIONS = 0x8, UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80, L2 = 0x100, R2 = 0x200,
       L1 = 0x400, R1 = 0x800, TRIANGLE = 0x1000, CIRCLE = 0x2000, CROSS = 0x4000, SQUARE = 0x8000, TOUCH = 0x100000 };
#define INTERCEPTED 0x80000000u

static SDL_Window *g_win;
static SDL_Rect g_area;

static void key(SDL_Scancode sc, int down)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.scancode = sc;
    e.key.keysym.sym = SDL_GetKeyFromScancode(sc);
    SDL_PushEvent(&e);
}

static void button(int b, int down)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.button = (Uint8)b;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    SDL_GetMouseState(&e.button.x, &e.button.y);
    SDL_PushEvent(&e);
}

/* Move the pointer by whole window pixels. A warp keeps SDL's own idea of the pointer (which the game's
 * SetCursorPos moves too) and sends the motion event. */
static void move(int dx, int dy)
{
    if (!dx && !dy) return;
    if (hle_screen_relative()) {
        SDL_Event e;
        memset(&e, 0, sizeof e);
        e.type = SDL_MOUSEMOTION;
        e.motion.xrel = dx, e.motion.yrel = dy;
        SDL_PushEvent(&e);
        return;
    }
    int x, y;
    SDL_GetMouseState(&x, &y);
    x += dx, y += dy;
    if (g_area.w > 0) {
        if (x < g_area.x) x = g_area.x;
        if (x > g_area.x + g_area.w - 1) x = g_area.x + g_area.w - 1;
        if (y < g_area.y) y = g_area.y;
        if (y > g_area.y + g_area.h - 1) y = g_area.y + g_area.h - 1;
    }
    SDL_WarpMouseInWindow(g_win, x, y);
}

static float axis(uint8_t v)
{
    float a = ((float)v - 128.0f) / 127.0f, m = fabsf(a);
    if (m < 0.12f) return 0;
    m = (m - 0.12f) / 0.88f;
    if (m > 1) m = 1;
    return a < 0 ? -m : m;
}

static SDL_Scancode letter(char k) { return (SDL_Scancode)(SDL_SCANCODE_A + (k - 'A')); }

/* Square: the knapsack's things, one after another, starting over with each commando. */
static char next_in_bag(void)
{
    static uint32_t whose;
    static char last;
    char keys[40];
    int n = game_bag(keys, 40), at = -1;
    if (game_selected() != whose) whose = game_selected(), last = 0;
    if (!n) return 0;
    for (int i = 0; i < n; i++)
        if (keys[i] == last) at = i;
    return last = keys[(at + 1) % n];
}

/* The hot keys differ between the games: Beyond the Call of Duty's pistol is Q (G is the Dutch contact's own
 * second one), and its men carry other things. */
#ifndef GAME_BTCOD
#define PISTOL_KEY   SDL_SCANCODE_G
#define SPECIALITIES "RUJQBEDMLK"
#else
#define PISTOL_KEY   pistol()
#define SPECIALITIES "UBEDGFITWNAJK"
static SDL_Scancode pistol(void)
{
    char keys[40];
    int n = game_bag(keys, 40), q = 0, g = 0;
    for (int i = 0; i < n; i++) q |= keys[i] == 'Q', g |= keys[i] == 'G';
    return g && !q ? SDL_SCANCODE_G : SDL_SCANCODE_Q;
}
#endif

/* D-pad left: what only this man has. */
static char speciality(void)
{
    char keys[40];
    int n = game_bag(keys, 40);
    for (const char *w = SPECIALITIES; *w; w++)
        for (int i = 0; i < n; i++)
            if (keys[i] == *w) return *w;
    return 'K';
}

static void pad(float dt)
{
    static int32_t handle = -1;
    static uint32_t next_try, held;
    static int arrows, commando;
    static SDL_Scancode sent[32];                   /* the key each pad button is holding */
    static float fx, fy;
    static int mouse_held;                          /* bit 0 left, 1 right: pressed in the game */
    static PadSample samples[16];
    if (handle < 0) {
        if (SDL_GetTicks() < next_try) return;
        next_try = SDL_GetTicks() + 1000;
        int32_t user = -1;
        sceUserServiceInitialize(NULL);
        scePadInit();
        if (sceUserServiceGetInitialUser(&user) < 0) return;
        handle = scePadOpen(user, 0, 0, NULL);
        if (handle < 0) handle = scePadGetHandle(user, 0, 0);
        if (handle >= 0) fprintf(stderr, "[input] controller opened\n");
        return;
    }
    int n = scePadRead(handle, samples, 16);
    if (n <= 0) return;
    PadSample s = samples[n - 1];
    int there = s.connected && !(s.buttons & INTERCEPTED);
    uint32_t b = there ? s.buttons : 0;
    if (pp_pad((b & L3) != 0, (b & R3) != 0)) b &= ~(uint32_t)(L3 | R3);
    uint32_t down = b & ~held, up = held & ~b;

    /* A name line: the keyboard, when it was the pad that clicked it (a USB mouse goes with a USB keyboard). */
    static uint32_t clicked;
    static int was_clicked;
    if (b & CROSS) clicked = SDL_GetTicks(), was_clicked = 1;
    char text[64];
    int max;
    if (game_text_opened(text, sizeof text, &max) && was_clicked && SDL_GetTicks() - clicked < 1000) {
        for (int i = 0; i < 32; i++)                        /* let go of everything the pad is holding */
            if (sent[i]) key(sent[i], 0), sent[i] = 0;
        for (int i = 0; i < 4; i++)
            if (arrows >> i & 1) key((SDL_Scancode[4]){SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN}[i], 0);
        arrows = 0;
        if (mouse_held & 1) button(SDL_BUTTON_LEFT, 0);
        if (mouse_held & 2) button(SDL_BUTTON_RIGHT, 0);
        mouse_held = 0;
        if (held & L1) key(SDL_SCANCODE_LCTRL, 0);
        if (held & R1) key(SDL_SCANCODE_LSHIFT, 0);
        ut_ps5_kb_open(text, (unsigned)max);
        down = 0;
    }
    if (ut_ps5_kb_active()) {
        static const struct { uint32_t pad; int sdl; } keys[] = {
            {CROSS, 0}, {CIRCLE, 1}, {SQUARE, 2}, {TRIANGLE, 3}, {OPTIONS, 6}, {0x400, 9}, {0x800, 10},
            {UP, 11}, {DOWN, 12}, {LEFT, 13}, {RIGHT, 14}};
        int state = 1;
        ut_ps5_kb_axis(0, (int)((there ? axis(s.lx) : 0) * 32767));
        ut_ps5_kb_axis(1, (int)((there ? axis(s.ly) : 0) * 32767));
        for (size_t i = 0; i < sizeof keys / sizeof *keys && state == 1; i++)
            if (down & keys[i].pad) state = ut_ps5_kb_button(keys[i].sdl);
        if (!game_text_editing()) ut_ps5_kb_button(1);      /* the line went away underneath */
        else if (state == 2 && ut_ps5_kb_result(text, sizeof text)) game_text_done(text);
        else if (state == 3) game_text_done(NULL);
        held = b;
        return;
    }

    /* the pointer: full deflection crosses the picture in about 1.4 s, small deflections are fine aim */
    float lx = there ? axis(s.lx) : 0, ly = there ? axis(s.ly) : 0;
    float mag = sqrtf(lx * lx + ly * ly), speed = (g_area.w > 0 ? g_area.w : 1920) * 0.7f * mag;
    fx += lx * speed * dt, fy += ly * speed * dt;
    move((int)fx, (int)fy);
    fx -= (int)fx, fy -= (int)fy;

    /* the map: the right stick holds the arrow keys */
    float rx = there ? axis(s.rx) : 0, ry = there ? axis(s.ry) : 0;
    int want = (rx < -0.3f) | (rx > 0.3f) << 1 | (ry < -0.3f) << 2 | (ry > 0.3f) << 3;
    static const SDL_Scancode arrow[4] = {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN};
    for (int i = 0; i < 4; i++)
        if ((want ^ arrows) >> i & 1) key(arrow[i], want >> i & 1);
    arrows = want;

    /* modifiers first, so a chord arrives in order */
    if (down & L1) key(SDL_SCANCODE_LCTRL, 1);
    if (down & R1) key(SDL_SCANCODE_LSHIFT, 1);
    if (down & CROSS) button(SDL_BUTTON_LEFT, 1), mouse_held |= 1;
    if (up & CROSS && mouse_held & 1) button(SDL_BUTTON_LEFT, 0), mouse_held &= ~1;
    if (down & CIRCLE) button(SDL_BUTTON_RIGHT, 1), mouse_held |= 2;
    if (up & CIRCLE && mouse_held & 2) button(SDL_BUTTON_RIGHT, 0), mouse_held &= ~2;

    if ((down & R2) && (b & L1)) {
        frame_rate(1);
        down &= ~(uint32_t)R2;
    }
    for (int i = 0; i < 32; i++) {
        uint32_t bit = 1u << i;
        if (up & bit && sent[i]) key(sent[i], 0), sent[i] = 0;
        if (!(down & bit)) continue;
        SDL_Scancode sc = 0;
        int shifted = (b & L1) != 0;
        char k;
        switch (bit) {
        case UP: sc = SDL_SCANCODE_H; break;
        case LEFT: sc = shifted ? SDL_SCANCODE_F1 : letter(speciality()); break;
        case RIGHT: sc = shifted ? SDL_SCANCODE_TAB : PISTOL_KEY; break;
        case DOWN: sc = SDL_SCANCODE_X; break;
        case SQUARE: if ((k = next_in_bag())) sc = letter(k); break;
        case TRIANGLE: {
            static int lying;
            int can = game_crawling_allowed();
            lying = can < 0 ? !lying : can;
            sc = lying ? SDL_SCANCODE_C : SDL_SCANCODE_S;
            break;
        }
        case L2: case R2:
            if (!game_select(bit == R2 ? 1 : -1)) {          /* no portraits to read: keys 1..6 in turn */
                commando = commando ? (commando - 1 + (bit == R2 ? 1 : 5)) % 6 + 1 : bit == R2 ? 1 : 6;
                sc = (SDL_Scancode)(SDL_SCANCODE_1 + commando - 1);
            }
            break;
        case L3: sc = SDL_SCANCODE_KP_PLUS; break;
        case R3: sc = SDL_SCANCODE_KP_MINUS; break;
        case OPTIONS: sc = shifted ? SDL_SCANCODE_S : SDL_SCANCODE_ESCAPE; break;
        case TOUCH: sc = shifted ? SDL_SCANCODE_L : SDL_SCANCODE_F10; break;
        }
        if (!sc) continue;
        /* F1 and Tab without the Ctrl that L1 is holding */
        if (sc == SDL_SCANCODE_F1 || sc == SDL_SCANCODE_TAB) key(SDL_SCANCODE_LCTRL, 0);
        key(sent[i] = sc, 1);
    }

    if (up & L1) key(SDL_SCANCODE_LCTRL, 0);
    if (up & R1) key(SDL_SCANCODE_LSHIFT, 0);
    held = b;
}

static void usb_mouse_and_keyboard(void)
{
    static int opened, keyboard_logged, mouse_logged;
    static int32_t mouse = -1, keyboard = -1;
    static uint32_t buttons;
    static uint16_t keys[16];
    static uint8_t mods;
    if (!opened) {
        opened = 1;
        char off[300];
        snprintf(off, sizeof off, "%s/no-kbm", ut_ps5_data_dir());
        if (access(off, F_OK) == 0) return;
        int32_t user = -1;
        sceUserServiceGetInitialUser(&user);
        const char *word = sceKernelGetFsSandboxRandomWord();
        const char *libs[2] = {"libSceMouse.sprx", "libSceKeyboard.sprx"};
        for (int i = 0; i < 2; i++) {
            char path[128];
            snprintf(path, sizeof path, "/%s/common/lib/%s", word ? word : "system", libs[i]);
            int module = sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
            fprintf(stderr, "[input] %s: 0x%08x\n", libs[i], (unsigned)module);
            if (module < 0) continue;
            if (i == 0) { sceMouseInit(); mouse = sceMouseOpen(user, 0, 0, NULL); }
            else { sceKeyboardInit(); keyboard = sceKeyboardOpen(user, 0, 0, NULL); }
        }
    }
    if (mouse >= 0) {
        static MouseSample m[64];
        int n = sceMouseRead(mouse, m, 64), dx = 0, dy = 0, wheel = 0;
        static const struct { uint32_t bit; int sdl; } map[3] = {{1, SDL_BUTTON_LEFT}, {2, SDL_BUTTON_RIGHT}, {4, SDL_BUTTON_MIDDLE}};
        for (int i = 0; i < n && i < 64; i++) {
            if (!m[i].connected || (m[i].buttons & INTERCEPTED)) continue;
            if (!mouse_logged++) fprintf(stderr, "[input] mouse connected\n");
            dx += m[i].x, dy += m[i].y, wheel += m[i].wheel;
            if (m[i].buttons != buttons) {
                move(dx, dy), dx = dy = 0;               /* a click lands where the movement before it ended */
                for (int k = 0; k < 3; k++)
                    if ((m[i].buttons ^ buttons) & map[k].bit) button(map[k].sdl, (m[i].buttons & map[k].bit) != 0);
                buttons = m[i].buttons;
            }
        }
        move(dx, dy);
        if (wheel) {
            SDL_Event e;
            memset(&e, 0, sizeof e);
            e.type = SDL_MOUSEWHEEL;
            e.wheel.y = wheel;
            SDL_PushEvent(&e);
        }
    }
    if (keyboard >= 0) {
        static KeySample k[16];
        int n = sceKeyboardRead(keyboard, k, 16);
        for (int i = 0; i < n && i < 16; i++) {
            uint16_t now[16] = {0};
            uint8_t m = 0;
            if (k[i].connected) {
                if (!keyboard_logged++) fprintf(stderr, "[input] keyboard connected\n");
                if (k[i].usages[0] >= 1 && k[i].usages[0] <= 3) continue;      /* "too many keys" */
                memcpy(now, k[i].usages, sizeof now);
                m = (uint8_t)k[i].modifiers;
            }
            for (int bit = 0; bit < 8; bit++)
                if ((m ^ mods) >> bit & 1) key((SDL_Scancode)(0xe0 + bit), m >> bit & 1);
            mods = m;
            for (int down = 0; down < 2; down++) {
                const uint16_t *from = down ? now : keys, *other = down ? keys : now;
                for (int a = 0; a < 16; a++) {
                    int also = 0;
                    for (int c = 0; c < 16; c++) also |= other[c] == from[a];
                    if (from[a] >= 4 && from[a] < 0xe0 && !also) key((SDL_Scancode)from[a], down);
                }
            }
            memcpy(keys, now, sizeof keys);
        }
    }
}

/* The game holds every frame for the seconds in this double of its exe (0.05: 20 a second), and moves things by
 * speed times the same number (BEL 0x5FBCDD, and the matching function in BCD). The community's "30 fps fix" shortens it. What counts frames instead of
 * seconds (animations, among others) then runs faster: that is the speed the player is choosing. L1+R2 goes round
 * 20 (the game's own, and the default), 25 (the 1998 CD's) and 30; the choice is kept in data/fps. */
#ifndef GAME_BTCOD
#define FRAME_SECONDS_AT 0x6E1A40ull
#else
#define FRAME_SECONDS_AT 0x685368ull
#endif
#define FRAME_SECONDS (*(volatile double *)(uintptr_t)(RECOMP_MEM_BASE + FRAME_SECONDS_AT))
static int g_fps;

static void frame_rate(int next)
{
    char path[300];
    snprintf(path, sizeof path, "%s/fps", ut_ps5_data_dir());
    if (!g_fps) {
        FILE *f = fopen(path, "r");
        if (!f || fscanf(f, "%d", &g_fps) != 1 || g_fps < 20 || g_fps > 60) g_fps = 20;
        if (f) fclose(f);
        fprintf(stderr, "[speed] %d frames a second\n", g_fps);
    }
    if (next) {
        g_fps = g_fps < 25 ? 25 : g_fps < 30 ? 30 : 20;
        FILE *f = fopen(path, "w");
        if (f) fprintf(f, "%d\n", g_fps), fclose(f);
        fprintf(stderr, "[speed] changed to %d frames a second\n", g_fps);
    }
    double seconds = 1.0 / g_fps, now = FRAME_SECONDS;
    if (now > 0.01 && now < 0.06 && fabs(now - seconds) > 1e-6) FRAME_SECONDS = seconds;   /* only over a frame time */
}

void ps5_input_poll(SDL_Window *window, const SDL_Rect *picture)
{
    frame_rate(0);
    static uint32_t last;
    uint32_t now = SDL_GetTicks();
    g_win = window, g_area = *picture;
    if (now - last < 4) return;
    float dt = last ? (now - last) / 1000.0f : 0;
    if (dt > 0.05f) dt = 0.05f;
    last = now;
    pad(dt);
    game_tick();
    usb_mouse_and_keyboard();
}
