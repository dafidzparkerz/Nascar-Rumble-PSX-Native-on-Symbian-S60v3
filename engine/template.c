/* @NAME@ */
static int game_where(void) { return 0; }                                /* a number for the place in the game (menu, level ...): log and names of the saved states */
static void game_sizes(void) { }
static void game_start(void) { }
#ifndef PHONE
static int game_film(const char *n) { (void)n; return 0; }
#endif
const char *game_place(int l) { (void)l; return "Game"; }
