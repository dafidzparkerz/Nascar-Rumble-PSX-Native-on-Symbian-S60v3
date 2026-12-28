/* NASCAR Rumble (USA, SLUS-01068) */
#include "../../engine/any/mdec.c"
#define CLOCK 0x800af714u                                               /* 300 a second, 5 at each blank; the race's own one, which can stand still, is 0x800af738 */
#define FLIP 0x800af720u                                                /* a finished picture waits for the blank */
/* ---- the system's events, as far as this game uses them: a function is called when the card is ready ---- */
enum { EVS = 16 }; static struct { u32 cl, spec, fn; int used, on; } s_ev[EVS];
H(OpenEvent) { int i; for (i = 0; i < EVS && s_ev[i].used; i++) ; if (i == EVS) { V0 = ~0u; return; } s_ev[i].used = 1; s_ev[i].on = 0; s_ev[i].cl = A0; s_ev[i].spec = A1; s_ev[i].fn = A2 == 0x1000 ? A3 : 0; V0 = 0xf1000000u + i; }
#define EVI int i = A0 & 0xffff; V0 = i < EVS; if (i >= EVS) return;
H(CloseEvent) { EVI s_ev[i].used = 0; } H(EnableEvent) { EVI s_ev[i].on = 1; } H(DisableEvent) { EVI s_ev[i].on = 0; } H(TestEvent) { hle_poll(); V0 = 0; } H(WaitEvent) { V0 = 1; }
static void ev_send(u32 cl, u32 spec) { int i; for (i = 0; i < EVS; i++) if (s_ev[i].used && s_ev[i].on && s_ev[i].fn && s_ev[i].cl == cl && s_ev[i].spec == spec) guest(s_ev[i].fn, 0, 0); }
H(DeliverEvent) { ev_send(A0, A1); }
/* ---- the memory card: a file of 128 KB as emulators have it, card/CARD.MCR, read and written in pieces of 128 bytes. The answer comes a moment later as an event ---- */
enum { CARDSZ = 0x20000 }; static struct { u32 cl, spec; int due; } s_cq[8]; static int s_cqn;
static void card_say(u32 cl, u32 spec) { if (s_cqn < 8) { s_cq[s_cqn].cl = cl; s_cq[s_cqn].spec = spec; s_cq[s_cqn++].due = s_vb; } }
static int card_file(void) { char n[300]; static NOSAVE u8 b[8192]; int f, z = 0, i, k, x; hle_sprintf(n, "%s/card", g_dir); p_mkdir(n); hle_sprintf(n, "%s/card/CARD.MCR", g_dir); if (p_stat(n, &z) == 1 && z == CARDSZ) return p_open(n, 2);
	f = p_open(n, 1); if (f < 0) return f; hle_log("card: a new one\n"); memset(b, 0, sizeof b); b[0] = 'M'; b[1] = 'C'; b[127] = 'M' ^ 'C'; for (i = 1; i < 16; i++) { u8 *d = b + i * 128; d[0] = 0xa0; d[8] = d[9] = 0xff; d[127] = 0xa0; }
	for (; i < 36; i++) { u8 *d = b + i * 128; d[0] = d[1] = d[2] = d[3] = d[8] = d[9] = 0xff; } memcpy(b + 63 * 128, b, 128); for (k = 0, x = 0; k < 16; k++) { if (p_write(f, k * 8192, b, 8192) != 8192) x = 1; memset(b, 0, sizeof b); } if (x) { p_close(f); return -1; } return f; }
static void card_rw(C *c, int wr) { int f = -1, at = (int)(A1 & 0x3ff) * 128, r = 0; if (!(A0 & 0xf0)) f = card_file(); if (f >= 0) { if (A2) r = (wr ? p_write(f, at, P(A2), 128) : p_read(f, at, P(A2), 128)) == 128; p_close(f); } card_say(0xf0000011u, f < 0 ? 0x100 : r ? 4 : 0x8000); V0 = 1; }
/* the drive's own event comes after the one the caller waits for: the game leaves the first out when it reads then */
static void card_hello(u32 ch) { u32 r = ch & 0xf0 ? 0x100 : 4; int i; for (i = 0; i < s_cqn; i++) if (s_cq[i].cl == 0xf4000001u) return; /* busy with the last one: both events ask again, that would never end */ card_say(0xf4000001u, r); card_say(0xf0000011u, r); }
H(_card_read) { card_rw(c, 0); } H(_card_write) { card_rw(c, 1); } H(_card_info) { card_hello(A0); V0 = 1; } H(_card_load) { card_hello(A0); V0 = 1; } H(_card_clear) { card_say(0xf0000011u, 4); V0 = 1; } H(_new_card) { V0 = 1; } H(_card_auto) { V0 = 0; } H(_card_status) { V0 = 1; } H(_bu_init) { V0 = 0; }
/* ---- the sound chip's interrupt: a voice comes past an address. The game sends the next piece of music or speech then ---- */
extern int g_irqHit; static u32 s_irqCb;
void irq_look(void); H(SpuSetIRQ) { if (A0 == 1 || A0 == 3) { g_irqHit = 0; g_spureg[0xd5] |= 0x40; irq_look(); } else g_spureg[0xd5] &= ~0x40; V0 = A0; } H(SpuSetIRQAddr) { g_spureg[0xd2] = A0 >> 3; irq_look(); V0 = A0; } H(SpuSetIRQCallback) { V0 = s_irqCb; s_irqCb = A0; }
#ifndef PHONE
void pokeTest(void);
#else
#define pokeTest()
#endif
static void game_poll(void) { pokeTest(); md_poll(); xfer_poll(); { int n = 0; while (g_irqHit && g_spureg[0xd5] & 0x40 && n++ < 8) { g_irqHit = 0; if (s_irqCb) guest(s_irqCb, 0, 0); xfer_poll(); } } if (s_cqn && s_cq[0].due != s_vb) { u32 a = s_cq[0].cl, b = s_cq[0].spec; int i; for (i = 1; i < s_cqn; i++) s_cq[i - 1] = s_cq[i]; s_cqn--; ev_send(a, b); } }
H(toupper) { V0 = A0 >= 'a' && A0 <= 'z' ? A0 - 32 : A0; }
/* ---- time and pictures. The race takes the time that went by since the last picture (0x800af6e0, up to 1/12 second) for its next step: any number of pictures a second gives the right speed ---- */
#ifndef LODT
#define LODT 5
#define LODC 4
#endif
#ifndef LIGHT0
#define LIGHT0 7
#endif
NOSAVED int g_trace; enum { PACE = 2 };
void f_8001a24c(C *), f_8001a8f0(C *), f_8001a8b4(C *), f_8001dcd4(C *), f_800269c0(C *), f_800285e4(C *), f_8001dac0(C *);
H(VSync) { V0 = VSync(A0); }
/* the end of a picture: shown at once, not at the next blank */
enum { ROOM = 32000 }; void gpu_pace(int, int); extern int g_optAuto; static NOSAVE u64 s_t0; static NOSAVE int s_race;
static void flip(void) { C x = s_c; S8(FLIP, 0); if (!g_noDraw) gpu_showDrawn(); s_noShow = 1; f_8001a8f0(&x); s_noShow = 0; x = s_c; f_8001a8b4(&x);
	if (s_race && g_optAuto && s_t0) gpu_pace((int)(plat_us() - s_t0), ROOM); s_race = 0;
	s_seen += PACE; if ((int)(s_vb - s_seen) > 1) s_seen = s_vb - 1; while ((int)(s_vb - s_seen) < 0) hle_wait(); s_t0 = g_optAuto ? plat_us() : 0;      /* a picture that took a little too long does not cost the next one its blank */
	 g_steps++; wantState(); if (!in_irq) pad_step(); }
static u32 s_ot; HW(8001a24c) { hle_poll(); if (L8(FLIP)) flip(); s_ot = !(A0 & 15) && !L32(0x800af6c8u) && !L8(0x800af708u) ? L32(0x800af5c0u + L32(0x800af5ccu) * 4) : 0; f_8001a24c(c); s_ot = 0; if (L8(FLIP)) flip(); }
HW(8001dcd4) { int k = L8(FLIP); S8(FLIP, 0); f_8001dcd4(c); S8(FLIP, k); }      /* at each blank: the clocks; the picture is shown by flip() */
#define LASTT 0x800af718u
static void tick(void) { while (L32(0x800af738u) == L32(LASTT)) hle_wait(); }
HW(800269c0) { tick(); f_800269c0(c); } HW(800285e4) { tick(); f_800285e4(c); } HW(8001dac0) { hle_poll(); f_8001dac0(c); }
void f_8009358c(C *); HW(8009358c) { hle_wait(); f_8009358c(c); }      /* the first screen looks for the card in a loop that ends with the clock */
/* Detail LIGHT (g_light): the game's own ways to draw less, meant for two players on one screen, also for one: 1: pieces of the course change to their plainer forms nearer by, 2: the cars too, 4: the farthest piece of the course is left out. What drives and what is hit stays the same */
NOSAVED int g_light = LIGHT0, g_lodT = LODT, g_lodC = LODC;      /* in eighths: how far off the pieces of the course and the cars change to their plainer forms */ 
void f_800641b8(C *), f_80013d20(C *), f_800637bc(C *);
HW(800641b8) { f_800641b8(c); if (g_light & 1) { int i; for (i = 0; i < 6; i += 2) S16(0x800af8f8u + i, L16(0x800af8f8u + i) * g_lodT >> 3); } }
HW(80013d20) { if (g_light & 2) A1 = 1; f_80013d20(c); if (g_light & 2) { u32 k = L32(0x800afa00u) * g_lodC >> 3; if (k > 3) { S32(0x800afa00u, k); S32(0x800afa04u, k << 1); S32(0x800afa08u, k << 2); S32(0x800afa0cu, 0x80000000u / (k >> 1)); } } }
HW(800637bc) { if (g_light & 4 && (int)A1 > 6) A1 -= 1; f_800637bc(c); }
NOSAVED int g_logImg;
#ifndef PHONE
static void listOut(u32);
#else
#define listOut(a)
#endif
/* The race's picture (not the mirror, not two players): the game sorts its polygons by depth and puts what is flat (instruments, texts) at depth 0, the last to be drawn. s_ot: where that part begins, so that all before it can be drawn smaller */
static u32 s_ot;
H(DrawOTag) { u32 f; listOut(A0); if (g_noDraw) return; f = s_ot ? L32(s_ot) & 0xffffff : 0; if (!f || f == 0xffffff) { DrawOTag(HP(A0)); return; } g_lowWorld = 1; s_race = 1; gpu_low(1); gpu_lowList(HP(0x80000000u | f)); DrawOTag(HP(A0)); gpu_lowList(0); gpu_low(0); }
H(PutDispEnv) { PutDispEnv(HP(A0)); V0 = A0; }
/* before it draws, the game stops the drawing chip to fetch some points of the last picture */
void f_800991e4(C *), f_80097b68(C *), f_800978f0(C *); HW(800991e4) { char n[64]; const char *q = (const char *)P(A0); int i; for (i = 0; q[i] && i < 63; i++) n[i] = q[i]; n[i] = 0; hle_log("film %s, %x %d %d\n", (u32)n, A1, A2, A3); f_800991e4(c); hle_log("film ended\n"); }
HW(80097b68) { f_80097b68(c); hle_log("film played: %d, ready %d\n", V0, L8(0x800af518u)); }
void f_8001bf28(C *); HW(8001bf28) { u32 a = A0; f_8001bf28(c); hle_log("open %s: %d\n", (u32)P(a), V0); }
/* The film player looks for the next sectors in a loop that only counts, while the drive's interrupt brings them: here it waits for them before it starts to look */
#define FILMS_ L32(0x800af998u)
static u32 s_filmWant; static int film_has(void) { u32 f = FILMS_; return (int)(L32(f + 0x448) * 2048 - (L32(f + 0x440) * 2048 + L32(f + 0x444))); }
static void film_wait(void) { u32 f = FILMS_, was; int n = 0; if (g_trace) hle_log("film: want %d has %d, 400: %x %x %x %x %x %x %x %x %x %x, rd %d %d\n", s_filmWant, film_has(), L32(f), L32(f + 4), L32(f + 0x408), L32(f + 0x40c), L32(f + 0x410), L32(f + 0x414), L32(f + 0x418), L32(f + 0x41c), L32(f + 0x424), L32(f + 0x43c), s_rd.on, s_rd.lba); while (n < 60 && L32(f + 0x414) && !L32(f + 0x43c) && film_has() < (int)s_filmWant && !plat_quit()) { was = L32(f + 0x448); hle_wait(); n = was == L32(f + 0x448) ? n + 1 : 0; } }
void f_80098a30(C *), f_80098644(C *); HW(80098a30) { u32 f = FILMS_, l = L32(L32(f + 0x42c) + 16) - L32(L32(f + 0x42c) + 4); s_filmWant = L32(A0) < l ? L32(A0) : l; film_wait(); f_80098a30(c); } HW(80098644) { f_80098644(c); film_wait(); }
#ifndef PHONE
/* tests: LIST=blank: what is in the drawing list then */
static void listOut(u32 a) { static int at = -1; int n = 0; const char *getenv(const char *); int atoi(const char *); if (at < 0) at = getenv("LIST") ? atoi(getenv("LIST")) : 0; if (!at || s_vb < at) return; at = 0; hle_log("list at %x\n", a);
	while (n++ < 20000) { u32 h = L32(a), k = h >> 24; if (k) { u32 q; hle_log("%x:", a); for (q = 1; q <= k && q < 13; q++) hle_log(" %x", L32(a + q * 4)); hle_log("\n"); } if ((h & 0xffffff) == 0xffffff) break; a = 0x80000000u | (h & 0x1fffff); } }
#endif
H(BreakDraw) { V0 = 0; } H(ContinueDraw) { V0 = 0; } H(IsIdleGPU) { V0 = 0; }
static int game_where(void) { return !L8(0x800af6c8u) ? 1 : 0; }
static void game_sizes(void) { }
static void game_start(void) { }
#ifndef PHONE
static int game_film(const char *n) { (void)n; return 0; }
#endif
const char *game_place(int l) { return l ? "Race" : "Menu"; }
#ifndef PHONE
/* tests: POKE="blank addr=value ...", hexadecimal, 32 bits: written into the console's memory once */
void pokeTest(void) { static int done, fin; { const char *getenv(const char *); int atoi(const char *); if (!fin) fin = getenv("FIN") ? atoi(getenv("FIN")) : -1; if (fin > 0 && s_vb >= fin) { u32 car = L32(L32(L32(0x800af730u) + 0xe0)); fin = -1; S32(car + 0xc9 * 4, 100000); S32(L32(0x800af744u) + 0x14, 1); hle_log("one more piece of road and the race is won\n"); } }
 const char *getenv(const char *), *q; char *strchr(const char *, int); int atoi(const char *); unsigned long strtoul(const char *, char **, int); if (done) return; q = getenv("POKE"); if (!q) { done = 1; return; } if (s_vb < atoi(q)) return; done = 1; while ((q = strchr(q, ' '))) { u32 a = strtoul(q + 1, 0, 16); const char *e = strchr(q + 1, '='); if (!e) break; hle_log("poke %x: %x\n", a, L32(a)); S32(a, strtoul(e + 1, 0, 16)); q = e; } }
#endif
