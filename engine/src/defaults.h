/* What a game's game.h may set, and what holds if it does not */
#ifndef HWBASE
#define HWBASE 0                        /* where scratchpad and chip registers lie in the console's memory (64 KB nobody uses). Not 0 for games that read through empty pointers; the same as hwbase in game.json */
#endif
#ifndef GPU_LOWW
#define GPU_LOWW 320                    /* width of the pictures that can be drawn smaller (3D Reso): 320 or 384 */
#endif
#ifndef GPU_LOWH
#define GPU_LOWH 240                    /* their height: 240, or 480 for a game that draws one page of 480 lines */
#endif
#ifndef GPU_CULL
#define GPU_CULL 1                      /* look for polygons hidden behind others */
#endif
#ifndef GPU_SHOWDRAWN                   /* before a finished picture is shown at once: which part of the memory it is (s_frame: where it was drawn, s_disp: what the game shows) */
#define GPU_SHOWDRAWN if (s_frame.w == s_disp.disp.w && s_frame.h == s_disp.disp.h) s_disp.disp = s_frame;
#endif
#ifndef FILM_SECS
#define FILM_SECS 10                    /* sectors to a picture of the films: 10 = 15 pictures a second, 5 = 30 */
#endif
#ifndef FILM_QUEUE
#define FILM_QUEUE (FILM_SECS > 5 ? 8 : 16)      /* pictures kept, and the most sectors one has */
#endif
#ifndef FILM_MAXS
#define FILM_MAXS (FILM_SECS > 5 ? 10 : 6)
#endif
#ifndef FILM_AHEAD
#define FILM_AHEAD 4
#endif
#ifndef FILM_PAGE
#define FILM_PAGE 240                   /* greatest height of a film */
#endif
#ifndef FILM_WIPE
#define FILM_WIPE 0                     /* clear the picture memory before a film */
#endif
#ifndef FILM_SKIP
#define FILM_SKIP (PAD_START | PAD_CIR | PAD_X)
#endif
#ifndef GAME_DISC
#define GAME_DISC "cd.c"                /* "cd.c" libcd, "ds.c" libds: "disc" in game.json */
#endif
#ifndef DISC_TRACKS
#define DISC_TRACKS 1                   /* tracks of the disc, for the case that some files are not there */
#endif
#ifndef CD_READING
#define CD_READING cd_pause();          /* reading data stops the music, as in the console's drive */
#endif
#ifndef GAME_XA
#define GAME_XA { 0, 0, 1, 0 }          /* { first sector, end, voices beside each other, samples to be read before the start }, ... */
#endif
#ifndef DISC_PATCH
#define DISC_PATCH(lba, b, n)           /* changes n sectors (2352 bytes each) that were read from sector lba on */
#endif
#ifndef GAME_READ
#define GAME_READ(lba, to, n)              /* cdx.c: n sectors from lba on were read to the address to */
#endif
#ifndef DS_FLUSH
#define DS_FLUSH drive_stop(); s_nans = 0; s_dr.cb = 0;
#endif
#ifndef GAME_ODE
#define GAME_ODE (s_vb & 1)             /* which half of a 480 line picture is on the screen */
#endif
#ifndef GAME_INITHEAP
#define GAME_INITHEAP
#endif
#ifndef GAME_STACKS
#define GAME_STACKS                     /* tests: reports the use of stacks the game has besides its own */
#endif
#ifndef PAD_FILTER
#define PAD_FILTER(b)                   /* changes the buttons right before the game gets them */
#endif
#ifndef GAME_MOTORS
#define GAME_MOTORS(a, n, b) if (n >= 2) { b[0] = a[0]; b[1] = a[1]; }
#endif
