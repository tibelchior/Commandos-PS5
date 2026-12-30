/* SDL2_ttf's calls as win32hle uses them, drawn by stb_truetype: 32-bit ARGB surfaces whose alpha is the coverage
 * (only 0 or 255 for "Solid"). No kerning, italic or underline: the game's GDI text does not need them. */
#define STB_TRUETYPE_IMPLEMENTATION
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL2/SDL_ttf.h>
#include "stb_truetype.h"

struct TTF_Font { stbtt_fontinfo info; unsigned char *data; float scale; int asc, desc; };
static int g_init;
int TTF_Init(void) { g_init = 1; return 0; }
int TTF_WasInit(void) { return g_init; }
const char *TTF_GetError(void) { return "cannot open the font"; }

TTF_Font *TTF_OpenFontRW(SDL_RWops *src, int freesrc, int ptsize)
{
    if (!src) return NULL;
    Sint64 n = SDL_RWsize(src);
    TTF_Font *f = n > 0 ? calloc(1, sizeof *f) : NULL;
    if (f && (f->data = malloc((size_t)n)) && SDL_RWread(src, f->data, 1, (size_t)n) == (size_t)n &&
        stbtt_InitFont(&f->info, f->data, stbtt_GetFontOffsetForIndex(f->data, 0))) {
        int asc, desc, gap;
        f->scale = stbtt_ScaleForMappingEmToPixels(&f->info, (float)ptsize);
        stbtt_GetFontVMetrics(&f->info, &asc, &desc, &gap);
        f->asc = (int)ceilf(asc * f->scale), f->desc = (int)floorf(desc * f->scale);
    } else if (f) {
        free(f->data), free(f), f = NULL;
    }
    if (freesrc) SDL_RWclose(src);
    return f;
}
TTF_Font *TTF_OpenFont(const char *file, int ptsize) { return TTF_OpenFontRW(SDL_RWFromFile(file, "rb"), 1, ptsize); }
void TTF_CloseFont(TTF_Font *f) { if (f) free(f->data), free(f); }
int TTF_FontAscent(const TTF_Font *f) { return f->asc; }
int TTF_FontDescent(const TTF_Font *f) { return f->desc; }
int TTF_FontHeight(const TTF_Font *f) { return f->asc - f->desc; }
char *TTF_FontFaceFamilyName(const TTF_Font *f) { (void)f; return NULL; }
void TTF_SetFontHinting(TTF_Font *f, int h) { (void)f, (void)h; }
void TTF_SetFontKerning(TTF_Font *f, int a) { (void)f, (void)a; }
void TTF_SetFontStyle(TTF_Font *f, int s) { (void)f, (void)s; }
int TTF_GlyphIsProvided(TTF_Font *f, Uint16 c) { return stbtt_FindGlyphIndex(&f->info, c) != 0; }

int TTF_GlyphMetrics(TTF_Font *f, Uint16 c, int *minx, int *maxx, int *miny, int *maxy, int *advance)
{
    int adv, lsb, x0, y0, x1, y1;
    stbtt_GetCodepointHMetrics(&f->info, c, &adv, &lsb);
    stbtt_GetCodepointBitmapBox(&f->info, c, f->scale, f->scale, &x0, &y0, &x1, &y1);
    if (minx) *minx = x0;
    if (maxx) *maxx = x1;
    if (miny) *miny = -y1;
    if (maxy) *maxy = -y0;
    if (advance) *advance = (int)lroundf(adv * f->scale);
    return 0;
}

int TTF_SizeUNICODE(TTF_Font *f, const Uint16 *s, int *w, int *h)
{
    int pen = 0, adv;
    for (; *s; s++) TTF_GlyphMetrics(f, *s, 0, 0, 0, 0, &adv), pen += adv;
    if (w) *w = pen;
    if (h) *h = TTF_FontHeight(f);
    return 0;
}

static Uint16 *wide(const char *s, int utf8)
{
    Uint16 *out = malloc((strlen(s) + 1) * 2), *o = out;
    while (out && *s) {
        unsigned c = (unsigned char)*s++;
        if (utf8 && c >= 0xC0) {
            int more = c >= 0xE0 ? 2 : 1;
            c &= more == 2 ? 0x0F : 0x1F;
            while (more-- && (*s & 0xC0) == 0x80) c = c << 6 | (*s++ & 0x3F);
        }
        *o++ = (Uint16)c;
    }
    if (out) *o = 0;
    return out;
}

int TTF_SizeText(TTF_Font *f, const char *s, int *w, int *h) { Uint16 *u = wide(s, 0); int r = TTF_SizeUNICODE(f, u, w, h); free(u); return r; }
int TTF_SizeUTF8(TTF_Font *f, const char *s, int *w, int *h) { Uint16 *u = wide(s, 1); int r = TTF_SizeUNICODE(f, u, w, h); free(u); return r; }

static SDL_Surface *draw(TTF_Font *f, const Uint16 *s, SDL_Color fg, int solid)
{
    int w, h, pen = 0, adv;
    TTF_SizeUNICODE(f, s, &w, &h);
    if (w <= 0 || h <= 0) return NULL;
    SDL_Surface *out = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!out) return NULL;
    Uint32 rgb = (Uint32)fg.r << 16 | (Uint32)fg.g << 8 | fg.b;
    for (; *s; s++, pen += adv) {
        int gw, gh, ox, oy;
        TTF_GlyphMetrics(f, *s, 0, 0, 0, 0, &adv);
        unsigned char *bm = stbtt_GetCodepointBitmap(&f->info, f->scale, f->scale, *s, &gw, &gh, &ox, &oy);
        for (int j = 0; bm && j < gh; j++) {
            int y = f->asc + oy + j;
            if (y < 0 || y >= h) continue;
            Uint32 *row = (Uint32 *)((Uint8 *)out->pixels + y * out->pitch);
            for (int i = 0; i < gw; i++) {
                int x = pen + ox + i, a = bm[j * gw + i];
                if (solid) a = a >= 128 ? 255 : 0;
                if (x >= 0 && x < w && a > (int)(row[x] >> 24)) row[x] = (Uint32)a << 24 | rgb;
            }
        }
        if (bm) stbtt_FreeBitmap(bm, NULL);
    }
    return out;
}
SDL_Surface *TTF_RenderUNICODE_Solid(TTF_Font *f, const Uint16 *s, SDL_Color c) { return draw(f, s, c, 1); }
SDL_Surface *TTF_RenderUNICODE_Blended(TTF_Font *f, const Uint16 *s, SDL_Color c) { return draw(f, s, c, 0); }
SDL_Surface *TTF_RenderUTF8_Blended(TTF_Font *f, const char *s, SDL_Color c)
{
    Uint16 *u = wide(s, 1);
    SDL_Surface *r = draw(f, u, c, 0);
    free(u);
    return r;
}
