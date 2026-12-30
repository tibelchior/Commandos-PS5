/* See ps5_game.c. All are called from the message pump, on the game's thread. */
#include <stdint.h>

int game_select(int dir);               /* next (+1) or previous (-1) commando; 0 outside a mission */
void game_tick(void);
int game_crawling_allowed(void);        /* 1: he can crawl, 0: he is down already, -1: no mission */
uint32_t game_selected(void);           /* an identity for the selected commando, or 0 */
int game_bag(char *keys, int max);      /* the hot keys of what is in the knapsack now, 'A'..'Z' */
/* The game's text lines. */
int game_text_opened(char *text, int capacity, int *max);   /* 1 once, when an edit has just begun */
int game_text_editing(void);
void game_text_done(const char *text);                       /* NULL: cancelled */
