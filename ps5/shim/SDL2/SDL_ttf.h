/* The part of SDL2_ttf that win32hle's GDI text uses, on stb_truetype (ps5/shim/ttf_stb.c). */
#ifndef COMMANDOS_SDL_TTF_H
#define COMMANDOS_SDL_TTF_H
#include <SDL2/SDL.h>
typedef struct TTF_Font TTF_Font;
#define TTF_HINTING_NORMAL 0
#define TTF_HINTING_MONO 2
#define TTF_STYLE_ITALIC 2
#define TTF_STYLE_UNDERLINE 4
int TTF_Init(void);
int TTF_WasInit(void);
const char *TTF_GetError(void);
TTF_Font *TTF_OpenFont(const char *file, int ptsize);
TTF_Font *TTF_OpenFontRW(SDL_RWops *src, int freesrc, int ptsize);
void TTF_CloseFont(TTF_Font *font);
int TTF_FontAscent(const TTF_Font *font);
int TTF_FontDescent(const TTF_Font *font);
int TTF_FontHeight(const TTF_Font *font);
char *TTF_FontFaceFamilyName(const TTF_Font *font);
void TTF_SetFontHinting(TTF_Font *font, int hinting);
void TTF_SetFontKerning(TTF_Font *font, int allowed);
void TTF_SetFontStyle(TTF_Font *font, int style);
int TTF_SizeText(TTF_Font *font, const char *text, int *w, int *h);
int TTF_SizeUTF8(TTF_Font *font, const char *text, int *w, int *h);
int TTF_SizeUNICODE(TTF_Font *font, const Uint16 *text, int *w, int *h);
int TTF_GlyphIsProvided(TTF_Font *font, Uint16 ch);
int TTF_GlyphMetrics(TTF_Font *font, Uint16 ch, int *minx, int *maxx, int *miny, int *maxy, int *advance);
SDL_Surface *TTF_RenderUNICODE_Solid(TTF_Font *font, const Uint16 *text, SDL_Color fg);
SDL_Surface *TTF_RenderUNICODE_Blended(TTF_Font *font, const Uint16 *text, SDL_Color fg);
SDL_Surface *TTF_RenderUTF8_Blended(TTF_Font *font, const char *text, SDL_Color fg);
#endif
