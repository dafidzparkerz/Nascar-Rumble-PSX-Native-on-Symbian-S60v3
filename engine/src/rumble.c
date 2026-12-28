/* The motors of the console's pad on a phone that has one: the game writes them into its own buffer (PadSetAct) at every look at the pad: byte 0 the small motor, on or off (it beats faster the nearer the line is to breaking), byte 1 the strength of the big one.
   rumble_game is called by the game's thread at every blank, rumble_tick by the phone's vibration thread every RUMBLE_MS. */
#include "plat_api.h"
#include "state.h"
#ifdef PHONE
#define MOTLOG
#else
char *getenv(const char *); void hle_log(const char *f, ...);
#define MOTLOG if (getenv("MOT")) hle_log("motors: small %u, big %u\n", v >> 8, v & 255);
#endif
static NOSAVE volatile unsigned s_mot, s_hits;                              /* strength 0 .. 255, + 256 small motor on; how often the small one went on: it may be shorter than a tick */
void rumble_game(const unsigned char *act) { unsigned v = act ? act[1] | (act[0] & 1) << 8 : 0; if (v == s_mot) return; MOTLOG if (v & ~s_mot & 256) s_hits++; s_mot = v; }
/* 0: still, 1 .. 100: this strong. steady: the phone knows different strengths; else the strength is made of turning on and off (five times a second) */
int rumble_tick(int away, int steady) {
	static NOSAVE unsigned seen, phase; unsigned v = s_mot, big = v & 255, h = s_hits, beat = h != seen || (v & 256); seen = h; phase = (phase + 1) & 3;
	if (away) return 0; if (beat) return 100; if (!big) { phase = 3; return 0; }                    /* the first tick after a rest is always on */
	return steady ? 40 + (int)big * 50 / 255 : phase < 1 + big * 3 / 256 ? 100 : 0; }
