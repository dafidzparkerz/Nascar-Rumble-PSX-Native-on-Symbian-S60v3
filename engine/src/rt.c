/* The console around the translated program: clock and picture interrupt, disc, pads, sound chip, drawing.  H(name): stands in for the function of that name
   in Sony's library, HA(address): for one without a name (tools/rec.py leaves them out). Arguments as on the console: r4-r7, then the stack; result in r2. */
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include "plat_api.h"
#include "rec.h"
#include "spad.h"
#include "state.h"
#include "lib.h"                                                        /* made by tools/rec.py: LIB_name = address of a variable or function of Sony's library in this game, 0: not there */
typedef unsigned long long u64; typedef long long s64;
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); int memcmp(const void *, const void *, __SIZE_TYPE__);
#define H(n) void h_##n(C *c)
#define HA(a) void h_##a(C *c)
#define HW(a) void h_##a(C *c)      /* the translated function stays as f_a */
#define A0 c->r[4]
#define A1 c->r[5]
#define A2 c->r[6]
#define A3 c->r[7]
#define ST(n) L32(c->r[29] + 4 * (n))
#define V0 c->r[2]
#define HP(a) ((a) ? (void *)P(a) : 0)
NOSAVE u8 g_ram[0x200000 + 4096] __attribute__((aligned(4096)));
#ifndef PHONE
static C s_c; u8 *memBad(u32 a, const char *f) { static int n; if (n++ < 60) hle_log("bad address %x in %s ra %x\n", a, (u32)f, s_c.r[31]); return g_ram + (a & 0x1fffff); }
#endif
short GEnv[8]; NOSAVE char g_dir[256]; static C s_c;
#include <stdarg.h>
static int fmt(char *o, int cap, const char *f, const u32 *a) { int n = 0;
#define PUT(c) { if (n < cap - 1) o[n] = c; n++; }
	for (; *f; f++) { int w = 0, z = 0, i = 0, neg = 0; char t[16]; u32 v; if (*f != '%') { PUT(*f); continue; } f++; if (*f == '0') z = 1; while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0'; while (*f == 'l') f++;
		if (!*f) break; if (*f == '%') { PUT('%'); continue; } if (*f == 'c') { PUT((char)*a++); continue; }
		if (*f == 's') { const char *s = (const char *)*a++; if (!s) s = "(null)"; while (*s) { PUT(*s); s++; } continue; }
		v = *a++; if (*f == 'd' && (int)v < 0) { neg = 1; v = -v; }
		if (*f == 'x' || *f == 'X') do t[i++] = "0123456789abcdef"[v & 15]; while (v >>= 4); else do t[i++] = '0' + v % 10; while (v /= 10);
		if (neg) t[i++] = '-'; for (; w > i; w--) PUT(z ? '0' : ' '); while (i) PUT(t[--i]); }
	o[n < cap ? n : cap - 1] = 0; return n; }
void hle_log(const char *f, ...) { char b[300]; va_list a; va_start(a, f); fmt(b, sizeof b, f, (const u32 *)a); plat_log(b); }
int hle_sprintf(char *o, const char *f, ...) { va_list a; int n; va_start(a, f); n = fmt(o, 1000, f, (const u32 *)a); return n; }
void BRK(u32 a) { static int n; if (n++ < 40) hle_log("stop instruction at %x (ra %x)\n", a, s_c.r[31]); }

/* what games/<name>/game.c has to have */
static int game_where(void);                                            /* a number for the place in the game: log and names of the saved states (game_place) */
static void game_sizes(void);                                           /* before the start and after the state window: the size of the 3D picture */
static void game_start(void);                                           /* the program is in memory, nothing has run yet */
static int game_film(const char *);                                     /* tests: plays one film alone; 0: no such thing */
/* ---- calls by address ---- */
extern const OvlEnt g_ovl[]; extern const int g_novl; extern const LbaEnt g_lba[];
enum { OVLS = 4 }; static int s_ov[OVLS] = { -1, -1, -1, -1 };          /* the overlays in memory: numbers in g_ovl. No two of them have the same place */
static struct { u32 a; Fn f; } s_dc[256];
static Fn find(const OvlEnt *o, u32 a) { int l = 0, h = *o->cnt - 1; while (l <= h) { int m = (l + h) >> 1; u32 x = o->t[m].a; if (x == a) return o->t[m].f; if (x < a) l = m + 1; else h = m - 1; } return 0; }
static const char *ovlName(void) { int i; for (i = 0; i < OVLS; i++) if (s_ov[i] >= 0) return g_ovl[s_ov[i]].n; return "none"; }
#ifdef JIT                                                              /* translated while the game runs: jit.c. g_hook is made by tools/rec.py: sorted, .o the overlay it belongs to, 0 the program */
#include "jit.h"
#ifndef ANYGAME
extern const HookEnt g_hook[]; extern const int g_nhook;
JitFn jit_hook(u32 a) { int l = 0, h = g_nhook - 1, i; while (l < h) { int m = (l + h) >> 1; if (g_hook[m].a < a) l = m + 1; else h = m; } for (; l < g_nhook && g_hook[l].a == a; l++) { if (!g_hook[l].o) return g_hook[l].f; for (i = 0; i < OVLS; i++) if (s_ov[i] == g_hook[l].o) return g_hook[l].f; } return 0; }
#endif
int jit_isCode(u32 a) { return a >= 0x80010000u && a < 0x80200000u; }
void jit_none(C *c) { static int n; if (n++ < 60) hle_log("no function (called near %x, overlay %s, place %d)\n", c->r[31], (u32)ovlName(), game_where()); V0 = 0; }
void jit_full(void) { p_exit(3); for (;;) ; }
void DYN(C *c, u32 a) { jit_call(c, a); }
#define NEWCODE(a, n) jit_changed(a, n)
#define JITCHECK jit_check();
#else
#define NEWCODE(a, n) ((void)0)
#define JITCHECK
void DYN(C *c, u32 a) { u32 k = a >> 2 & 255; int i; Fn f; if (s_dc[k].a == a) { s_dc[k].f(c); return; }
	f = find(&g_ovl[0], a); for (i = 0; !f && i < OVLS; i++) if (s_ov[i] >= 0) f = find(&g_ovl[s_ov[i]], a);
	if (!f) { static int n; if (n++ < 60) hle_log("no function at %x (called near %x, overlay %s, place %d)\n", a, c->r[31], (u32)ovlName(), game_where()); V0 = 0; return; }
	s_dc[k].a = a; s_dc[k].f = f; f(c); }
#endif
/* data from sector lba on was read to the address to: a program that lies there is a new one from now on */
static void ovl_loaded(int lba, u32 to) { int i, j, hit = 0, now_ = -1; for (j = 1; j < g_novl; j++) if (g_ovl[j].base == to) hit = 1; if (!hit) return;
	for (i = 0; g_lba[i].lba >= 0; i++) if (g_lba[i].lba == lba && g_ovl[g_lba[i].ovl].base == to) now_ = g_lba[i].ovl;
	for (i = 0; i < OVLS; i++) if (s_ov[i] >= 0 && g_ovl[s_ov[i]].base == to) s_ov[i] = -1; if (now_ >= 0) { for (i = 0; i < OVLS - 1 && s_ov[i] >= 0; i++) ; s_ov[i] = now_; }
	memset(s_dc, 0, sizeof s_dc); hle_log("overlay %s, sector %d\n", (u32)(now_ < 0 ? "?" : g_ovl[now_].n), lba); }
/* the program's own functions called from here, e.g. as an interrupt: with registers of their own and, as on the console, a stack of their own: the game puts its own into the 1 KB scratchpad while it draws */
static u32 guest(u32 f, u32 a, u32 b) { static u32 sp; C x = s_c; u32 was = sp; x.r[29] = sp ? sp - 512 : 0x8000d000u; sp = x.r[29]; x.r[4] = a; x.r[5] = b; x.r[31] = 0; DYN(&x, f); sp = was; return x.r[2]; }

#ifndef PHONE
void hle_stacks(void);
u32 hle_guest(u32 f, u32 a, u32 b) { return guest(f, a, b); }
#endif

/* ---- clock and picture interrupt ---- */
#define VB_US 16718
static u64 s_next; static int s_vb, s_seen, in_irq, s_ssOn; static u32 s_vbCb; static void pad_put(void); static void pad_step(void); static NOSAVE int s_vbReal; static void drive(void), disc_tick(void), card_done(void); static int s_padOn;
static NOSAVE int s_stop; static NOSAVE u64 s_held; static NOSAVE s64 s_off;      /* the clock stands still while a state is saved or loaded, and goes on from the state's time */
static u64 now(void) { return s_stop ? s_held : plat_us() + s_off; }
u64 hle_now(void) { return now(); } void hle_setNow(u64 t) { s_held = t; } void hle_away(int begin) { if (begin) { s_held = now(); s_stop = 1; } else if (s_stop) { s_off = s_held - plat_us(); s_stop = 0; } }
static void wantState(void);
static void rumble(void);
#ifdef ANYGAME
static void st_poll(void), md_poll(void);
static void any_poll(void), any_blank(void); static int s_dsDue;
#define FILMS st_poll(); md_poll(); any_poll();
#define BLANK any_blank();
#define DRAWN s_dsDue = 1;
#else
#define DRAWN
#define BLANK
#ifdef GAME_POLL                                                        /* game.c: game_poll(), called whenever the clock is looked at */
static void game_poll(void);
#define FILMS game_poll();
#else
#define FILMS
#endif
#endif
static void vblank(void) { s_vb++; s_vbReal++; pad_put(); if (s_vbCb) guest(s_vbCb, 0, 0); rumble(); BLANK if (s_ssOn && LIB_SsSeqCalledTbyT) guest(LIB_SsSeqCalledTbyT, 0, 0); disc_tick(); card_done(); spu_sync(); }
void hle_poll(void) { u64 n; if (in_irq) return; if (plat_quit()) p_exit(0); in_irq = 1; n = now(); if (!s_next) s_next = n + VB_US; if (n > s_next + 30 * VB_US) s_next = n; while (n >= s_next) { vblank(); s_next += VB_US; } drive(); FILMS gpu_vblank(); in_irq = 0; }
static int loading(void);
void hle_wait(void) { u64 n; hle_poll(); if (in_irq) return; n = now(); if (n < s_next) { unsigned t = (unsigned)(s_next - n); if (loading() && t > 2000) t = 2000; plat_sleep_us(t); } hle_poll(); }
#ifdef JIT_SPIN
static int s_crit; void hle_wait(void);
/* a loop went round 200 times without anything else: nothing has changed since the last time: sleep until the next blank */
void jit_spin(C *c) { static u32 was[34]; int i, same = 1; c->spin = 200; if (s_crit || in_irq) return; for (i = 0; i < 34; i++) { if (was[i] != c->r[i]) same = 0; was[i] = c->r[i]; } if (same) hle_wait(); else hle_poll(); }
#endif
int VSync(int mode) { int t; if (mode < 0) { hle_poll(); return s_vb; } if (mode == 1) return (int)((now() / 64) & 0xffff); hle_poll(); if (in_irq) return 0;
	if (mode == 0) t = s_vb + 1; else { t = s_seen + mode; if (t < s_vb - 3) t = s_vb; } while (s_vb < t) hle_wait(); s_seen = mode ? t : s_vb; return 0; }
/* Frame skip. pace() waits for the blank k after the last step's and says whether the step came too late; lag: how many blanks a step may be late before the clock gives up. What is done about it is the game's part (step() in game.c) */
NOSAVED int g_optSkip = 1; int g_steps, g_skipped, g_tHollow; static int s_skNow; extern int s_skipDraw, s_noShow; void gpu_showDrawn(void); NOSAVED int g_tOld;
static int pace(int k, int lag) { int t = s_seen + k; if (in_irq) return 0; hle_poll(); if (s_vb > t + lag) { VSync(0); return 0; } if (s_vb > t) { s_seen = t; return 1; } while (s_vb < t) hle_wait(); s_seen = t; return 0; }
/* ---- the system ---- */
#ifdef JIT_SPIN
#define CRIT(n) s_crit = n;
#else
#define CRIT(n)
#endif
#ifndef GAME_VSYNC                                                      /* else in game.c */
static void step(int k) { int late = pace(k, 4); s_skNow = !s_skNow && (g_tHollow || (late && g_optSkip)); g_steps++; g_skipped += s_skNow; wantState(); if (!in_irq) pad_step(); }
H(VSync) { int m = A0; if (m == 1 || m < 0) { V0 = VSync(m); return; } step(m > 1 ? m : 1); V0 = 0; }
#endif
H(VSyncCallback) { V0 = s_vbCb; s_vbCb = A0; }
#ifndef ANYGAME
H(InterruptCallback) { if (A1) hle_log("InterruptCallback %x %x\n", A0, A1); V0 = 0; }
#endif
H(ResetCallback) { V0 = 0; } H(StopCallback) { V0 = 0; } H(DMACallback) { V0 = 0; } H(SetIntrMask) { V0 = 0; }
H(SsStart) { s_ssOn = 1; V0 = 0; } H(SsStart2) { s_ssOn = 1; V0 = 0; } H(SsEnd) { s_ssOn = 0; V0 = 0; }      /* the music's step, once for each picture tick. SpuInit is the translated one: it switches the chip on */
H(GetODE) { V0 = GAME_ODE; } H(GetVideoMode) { V0 = 0; }                              /* NTSC */
H(EnterCriticalSection) { CRIT(1) V0 = 1; } H(ExitCriticalSection) { CRIT(0) hle_poll(); } H(_96_remove) { V0 = 0; }
#ifndef ANYGAME                                                         /* else in engine/any/bios.c */

#ifdef GAME_RCNT                                                        /* timer 1 counts lines of the picture */
H(GetRCnt) { V0 = (A0 & 3) == 1 ? (u32)(now() * 15734 / 1000000) & 0xffff : 0; }
#else
H(GetRCnt) { V0 = 0; }
#endif
H(ResetRCnt) { V0 = 1; } H(SetRCnt) { V0 = 1; } H(InitHeap) { V0 = 0; GAME_INITHEAP } H(DrawSyncCallback) { V0 = 0; }
#endif
H(FlushCache) { JITCHECK } H(ChangeClearPAD) { } H(ChangeClearRCnt) { V0 = 0; } H(_patch_gte) { }
H(SystemError) { hle_log("system error %c %d, called at %x\n", A0, A1, c->r[31]); } H(Exec) { V0 = 0; }
H(bzero) { if (A0 && (int)A1 > 0) { if (A0 - 0x80000000u + A1 > 0x200000u) hle_log("bzero %x %x\n", A0, A1); else memset(P(A0), 0, A1); } V0 = A0; }
H(memcpy) { if (A0) memcpy(P(A0), P(A1), A2); V0 = A0; }
static u32 s_seed = 1; H(rand) { s_seed = s_seed * 0x41C64E6Du + 0x3039; V0 = s_seed >> 16 & 0x7fff; }

#ifdef PCTEST
int g_noSrand;                                                          /* tests: the first ports ignored it */
H(srand) { if (!g_noSrand) s_seed = A0; }
#else
H(srand) { s_seed = A0; }
#endif
 H(strcmp) { const u8 *a = P(A0), *b = P(A1); while (*a && *a == *b) a++, b++; V0 = *a - *b; }
H(strncmp) { const u8 *a = P(A0), *b = P(A1); int n = A2; V0 = 0; for (; n > 0; n--, a++, b++) { if (*a != *b) { V0 = *a - *b; return; } if (!*a) return; } }
H(memset) { if (A0) memset(P(A0), A1, A2); V0 = A0; } H(strlen) { const u8 *a = P(A0); int n = 0; if (A0) while (a[n]) n++; V0 = n; } H(strcat) { u8 *d = P(A0); const u8 *s = P(A1); while (*d) d++; while ((*d++ = *s++)) ; V0 = A0; }
H(memmove) { u8 *d = P(A0); const u8 *s = P(A1); int n = A2; if (d < s) while (n-- > 0) *d++ = *s++; else while (n-- > 0) d[n] = s[n]; V0 = A0; } H(memchr) { const u8 *s = P(A0); int i; V0 = 0; for (i = 0; i < (int)A2; i++) if (s[i] == (u8)A1) { V0 = A0 + i; return; } }
H(strncpy) { u8 *d = P(A0); const u8 *s = P(A1); int n = A2; while (n > 0) { n--; if (!(*d++ = *s++)) break; } while (n-- > 0) *d++ = 0; V0 = A0; }
H(strcpy) { u8 *d = P(A0); const u8 *s = P(A1); while ((*d++ = *s++)) ; V0 = A0; }
H(puts) { plat_log("game: "); plat_log((const char *)P(A0)); plat_log("\n"); V0 = 0; }
H(printf) { char b[300]; u32 a[8]; int i, k = 0; const char *f = (const char *)P(A0); a[0] = A1; a[1] = A2; a[2] = A3; for (i = 3; i < 8; i++) a[i] = ST(i + 1); for (i = 0; f[i] && k < 8; i++) if (f[i] == '%') { i++; while ((f[i] >= '0' && f[i] <= '9') || f[i] == 'l') i++; if (!f[i]) break; if (f[i] == 's') a[k] = a[k] ? (u32)P(a[k]) : 0; if (f[i] != '%') k++; } fmt(b, sizeof b, f, a); plat_log("game: "); plat_log(b); V0 = 0; }
/* ---- events, memory card ---- */
#if !defined(ANYGAME) && !defined(GAME_EVENTS)                           /* else in game.c */
H(OpenEvent) { static int n; V0 = 0xf1000000u + n++; } H(CloseEvent) { V0 = 1; } H(EnableEvent) { V0 = 1; } H(DisableEvent) { V0 = 1; } H(TestEvent) { hle_poll(); V0 = 1; } H(WaitEvent) { V0 = 1; } H(DeliverEvent) { }
#endif
#if !defined(ANYGAME) && !defined(GAME_EVENTS)
H(_bu_init) { } H(_card_info) { V0 = 1; } H(_card_load) { V0 = 1; } H(_card_clear) { V0 = 1; } H(_card_write) { V0 = 1; } H(_card_read) { V0 = 1; } H(_new_card) { } H(_card_status) { V0 = 1; }
#endif
H(MemCardStop) { } H(InitCARD) { } H(StartCARD) { } H(StopCARD) { } H(MemCardInit) { } H(MemCardEnd) { } H(_ExitCard) { }        
/* the card is a folder with a file for each saved game. Results: 0 good, 5 no such file, 6 it is there already, 1 no card (the phone's card cannot be written) */
static int s_mc, s_mcr, s_mcTold; static u32 s_mcCb; H(MemCardCallback) { V0 = s_mcCb; s_mcCb = A0; } static void card_done(void) { if (!s_mc) s_mcTold = 0; else if (s_mcCb && !s_mcTold) { s_mcTold = 1; guest(s_mcCb, s_mc, s_mcr); } }
 /* letters a file cannot have are written as _ and their number: this game tells its drivers apart by such letters only */
static int cardPut(char *o, const char *p) { int i, k = 0; for (i = 0; i < 20 && (u8)p[i] > 32; i++) { u8 x = p[i]; if ((x >= '0' && x <= '9') || (x >= 'A' && x <= 'Z') || (x >= 'a' && x <= 'z') || x == '-') o[k++] = x; else { o[k++] = '_'; o[k++] = "0123456789ABCDEF"[x >> 4]; o[k++] = "0123456789ABCDEF"[x & 15]; } } o[k] = 0; return k; }
static void cardName(char *o, u32 n) { int k = 0; hle_sprintf(o, "%s/card", g_dir); p_mkdir(o); while (o[k]) k++; o[k++] = '/'; cardPut(o + k, (const char *)P(n)); }        /* a name of 20 letters ends without a zero */
H(MemCardStart) { } static int s_mcKnown;                          /* a card that was not there before has to be accepted first (3); the second place has none (1) */
H(MemCardExist) { s_mc = 1; s_mcTold = 0; s_mcr = A0 ? 1 : s_mcKnown ? 0 : 3; V0 = 1; } H(MemCardAccept) { s_mc = 2; s_mcTold = 0; s_mcr = A0 ? 1 : 0; if (!A0) s_mcKnown = 1; V0 = 1; }
/* a file opened, read or written in pieces, closed */
static char s_mcName[24]; static void cardRW(C *c, int wr);
H(MemCardOpen) { char n[300]; int z, i; if (A0) { V0 = 1; return; } cardName(n, A1); if (p_stat(n, &z) != 1) { hle_log("card: %s is not there\n", (u32)n); V0 = 5; return; } for (i = 0; i < 20 && L8(A1 + i) > 32; i++) s_mcName[i] = L8(A1 + i); s_mcName[i] = 0; V0 = 0; } H(MemCardClose) { s_mcName[0] = 0; }
H(MemCardReadData) { cardRW(c, 0); } H(MemCardWriteData) { cardRW(c, 1); } H(MemCardFormat) { V0 = 0; }
H(MemCardReadFile) { char n[300]; int f, z = ST(4); cardName(n, A1); f = p_open(n, 0); s_mc = 3; s_mcTold = 0; s_mcr = 5; if (f >= 0) { s_mcr = p_read(f, A3, P(A2), z) == z ? 0 : 2; p_close(f); } hle_log("card: read %s, %d bytes: %d\n", (u32)n, z, s_mcr); V0 = 1; }
H(MemCardWriteFile) { static NOSAVE u8 b[8192]; char n[300], t[310]; int f, i, k, z = ST(4), at = A3, have = 0, bad = 0; cardName(n, A1); hle_sprintf(t, "%s.tmp", n); s_mc = 4; s_mcTold = 0; s_mcr = 5;
	if (p_stat(n, &have) == 1) { f = p_open(t, 1); if (f < 0) bad = 1; else { int o = p_open(n, 0); for (i = 0; !bad && i < have; i += k) { k = have - i < 8192 ? have - i : 8192; bad = o < 0 || p_read(o, i, b, k) != k || p_write(f, i, b, k) != k; } if (o >= 0) p_close(o); if (!bad) bad = p_write(f, at, P(A2), z) != z; p_close(f); if (!bad) { p_remove(n); bad = p_rename(t, n) != 0; } else p_remove(t); } s_mcr = bad ? 2 : 0; }
	hle_log("card: write %s, %d bytes at %d: %d\n", (u32)n, z, at, s_mcr); V0 = 1; }
static void cardRW(C *c, int wr) { char n[300]; int f, i, k = 0; hle_sprintf(n, "%s/card/", g_dir); while (n[k]) k++; cardPut(n + k, s_mcName); s_mc = 3 + wr; s_mcTold = 0; s_mcr = 5; V0 = 1; f = s_mcName[0] ? p_open(n, wr ? 2 : 0) : -1; if (f >= 0) { s_mcr = (wr ? p_write(f, A1, P(A0), A2) : p_read(f, A1, P(A0), A2)) == (int)A2 ? 0 : 2; p_close(f); } hle_log("card: %s %d bytes at %d: %d\n", (u32)(wr ? "write" : "read"), A2, A1, s_mcr); }
static void cardAdd(u32 name);
H(MemCardCreateFile) { static NOSAVE u8 b[8192]; char n[300]; int f, i, z; cardName(n, A1); if (p_stat(n, &z) == 1) V0 = 6; else { f = p_open(n, 1); V0 = f < 0 ? 1 : 0; for (i = 0; f >= 0 && i < (int)A2; i++) if (p_write(f, i * 8192, b, 8192) != 8192) V0 = 1; if (f >= 0) p_close(f); if (V0) p_remove(n); else cardAdd(A1); } hle_log("card: new %s, %d blocks: %d\n", (u32)n, A2, V0); }
/* the names lie in card/LIST, 32 bytes each, written when a file is made; the game always asks for all (*) */
static void listName(char *o) { hle_sprintf(o, "%s/card", g_dir); p_mkdir(o); hle_sprintf(o, "%s/card/LIST", g_dir); }
static void cardAdd(u32 name) { char l[300], r[32], m[32]; const char *p = (const char *)P(name); int f, z = 0, i, k; listName(l); memset(r, 0, 32); for (k = 0; k < 20 && *p > 32; k++) r[k] = *p++; if (p_stat(l, &z) != 1) z = 0; z &= ~31; f = p_open(l, z ? 2 : 1); if (f < 0) return; for (i = 0; i < z; i += 32) if (p_read(f, i, m, 32) == 32 && !memcmp(m, r, 32)) break; if (i >= z) p_write(f, z, r, 32); p_close(f); }
H(MemCardGetDirentry) { char l[300], r[32]; int f, i, k, z = 0, n = 0, at = 0, ofs = ST(4), max = ST(5), y; u32 d; listName(l); f = p_stat(l, &z) == 1 ? p_open(l, 0) : -1;
	for (i = 0; f >= 0 && i + 32 <= z; i += 32) { if (p_read(f, i, r, 32) != 32) break; r[20] = 0; if (A0) break; { char q[64]; cardPut(q, r); hle_sprintf(l, "%s/card/%s", g_dir, q); } for (k = 0; r[k]; k++) if (r[k] == '/') break; if (r[k] || p_stat(l, &y) != 1) continue; if (at++ < ofs || n >= max) continue;
		if (A2) { d = A2 + n * 40; memset(P(d), 0, 40); for (k = 0; r[k]; k++) S8(d + k, r[k]); S32(d + 20, 0x50); S32(d + 24, y); } n++; }
	if (f >= 0) p_close(f); if (A3) S32(A3, n); V0 = 0; hle_log("card: %d files\n", n); }
H(MemCardSync) { hle_poll(); if (!s_mc) { V0 = -1; return; } if (A1) S32(A1, s_mc); if (A2) S32(A2, s_mcr); s_mc = 0; V0 = 1; }
H(open) { V0 = -1; } H(close) { V0 = -1; } H(read) { V0 = -1; } H(write) { V0 = -1; } H(lseek) { V0 = -1; } H(firstfile) { V0 = 0; } H(nextfile) { V0 = 0; } H(format) { V0 = 0; } H(erase) { V0 = 0; }
/* ---- pads ---- */
static u32 s_pad[2], s_act; static int s_actN;
static NOSAVE u32 s_padNow; static NOSAVE int s_padEnd;
static void pad_put(void) { u32 b; if (!s_padOn || !s_pad[0]) return; b = ~(s_vbReal < s_padEnd ? s_padNow : plat_buttons()); S8(s_pad[0], 0); S8(s_pad[0] + 1, 0x41); S8(s_pad[0] + 2, b); S8(s_pad[0] + 3, b >> 8); if (s_pad[1]) S8(s_pad[1], 0xff); }
/* The game looks at the pad once a step, 33 ms or more apart. Called right before it: a key pressed and let go in between still counts for this step, one let go and pressed again is let go now and pressed in the next (as in the CTR port) */
static void pad_step(void) { static NOSAVE u8 h0[16], r0[16]; static NOSAVE u32 last, carry; const volatile unsigned char *n = plat_key_counts(); u32 hit = 0, rel = 0, b, again; int i;
	for (i = 0; n && i < 16; i++) { u8 h = n[i], r = n[16 + i]; if ((signed char)(h - h0[i]) > 0) hit |= 1u << i; if (r != r0[i]) rel |= 1u << i; h0[i] = h; r0[i] = r; }
	b = plat_buttons() | hit | carry; again = last & rel & hit; b &= ~again; carry = again; last = b; PAD_FILTER(b) s_padNow = b; s_padEnd = s_vbReal + 6; pad_put(); }
/* what the game wants of the motors: GAME_MOTORS(a, n, b) takes the small one (0 or 1) and the big one (0 to 255) out of its n bytes a */
static void rumble(void) { u8 b[2] = { 0, 0 }; const u8 *a = s_padOn && s_act ? (const u8 *)P(s_act) : 0; if (a) { GAME_MOTORS(a, s_actN, b) } rumble_game(a ? b : 0); }
H(SetMem) { } H(PadInitDirect) { s_pad[0] = A0; s_pad[1] = A1; S8(A0, 0xff); S8(A1, 0xff); } H(PadStartCom) { s_padOn = 1; } H(PadStopCom) { s_padOn = 0; }
H(PadGetState) { V0 = A0 ? 0 : 6; } H(PadSetAct) { if (!A0) { s_act = A1; s_actN = A2; } } H(PadSetActAlign) { V0 = 1; } H(PadInfoAct) { V0 = A0 ? 0 : (int)A1 < 0 ? 2 : 1; } H(PadInfoMode) { V0 = A0 == 0 && A1 == 1 ? 4 : 0; } H(PadSetMainMode) { V0 = 1; } H(PadChkVsync) { V0 = 1; }

/* ---- disc: the library the game uses, cd.c (libcd) or ds.c (libds) ---- */
#include "disc.c"
#include GAME_DISC
/* ---- drawing ---- */
/* the library's own functions that build commands (SetDrawEnv) keep areas inside the picture memory: they need its size */
H(ResetGraph) { V0 = ResetGraph(A0); if (LIB_GEnv) { S16(LIB_GEnv + 4, 1024); S16(LIB_GEnv + 6, 512); } } H(FntLoad) { } H(FntOpen) { V0 = 0; } H(FntPrint) { V0 = 0; } H(SetGraphDebug) { V0 = 0; } H(DrawSync) { V0 = DrawSync(A0); } H(SetDispMask) { SetDispMask(A0); }
/* the drawing chip looks at 10 bits of x and 9 of y only: pictures sent to x 1856 land at 832 (NASCAR Rumble) */
static RECT *wrapR(u32 a) { static RECT q; if (!a) return 0; memcpy(&q, P(a), sizeof q); q.x &= 1023; q.y &= 511; return &q; }
H(ClearImage) { V0 = ClearImage(HP(A0), A1, A2, A3); } H(ClearImage2) { V0 = ClearImage(HP(A0), A1, A2, A3); } H(LoadImage2) { V0 = LoadImage(wrapR(A0), HP(A1)); } H(StoreImage2) { V0 = StoreImage(wrapR(A0), HP(A1)); } H(MoveImage2) { V0 = MoveImage(wrapR(A0), A1 & 1023, A2 & 511); }
#ifndef PHONE
extern int g_trace __attribute__((weak));
#define IMGLOG if (&g_trace && g_trace) hle_log("load %d %d %d %d from %x sum %x ra %x\n", L16S(A0), L16S(A0 + 2), L16S(A0 + 4), L16S(A0 + 6), A1, L32(A1), c->r[31]);
#else
#define IMGLOG
#endif
H(LoadImage) { IMGLOG V0 = LoadImage(wrapR(A0), HP(A1)); } H(StoreImage) { V0 = StoreImage(wrapR(A0), HP(A1)); } H(MoveImage) { V0 = MoveImage(wrapR(A0), A1 & 1023, A2 & 511); }
extern int g_lowWorld, g_optW, g_optH; void gpu_low(int), gpu_lowList(void *), gpu_stage(int); extern int g_noDraw;
#ifdef PHONE
int g_noDraw;                                                            /* tests: the pictures nobody looks at are not drawn */
#endif
#ifndef GAME_DRAW                                                       /* else in game.c */
H(DrawOTag) { DRAWN if (g_noDraw) return; s_skipDraw = s_skNow; DrawOTag(HP(A0)); s_skipDraw = 0; } H(PutDispEnv) { s_noShow = s_skNow; PutDispEnv(HP(A0)); s_noShow = 0; V0 = A0; }
#endif
/* parts of a list that set the place to draw */
static u32 areaWord(u32 k, int x, int y) { x = (s16)x; y = (s16)y; if (x < 0) x = 0; if (x > 1023) x = 1023; if (y < 0) y = 0; if (y > 511) y = 511; return k | (u32)y << 10 | (u32)x; }
H(SetDrawArea) { int x = (s16)L16(A1), y = (s16)L16(A1 + 2), w = L16(A1 + 4), h = L16(A1 + 6); S8(A0 + 3, 2); S32(A0 + 4, areaWord(0xe3000000, x, y)); S32(A0 + 8, areaWord(0xe4000000, x + w - 1, y + h - 1)); }
H(SetDrawOffset) { u32 v = 0xe5000000 | (L16(A1 + 2) & 0x7ff) << 11 | (L16(A1) & 0x7ff); S8(A0 + 3, 2); S32(A0 + 4, v); S32(A0 + 8, 0); }
H(DrawPrim) { DrawPrim(HP(A0)); } H(PutDrawEnv) { PutDrawEnv(HP(A0)); V0 = A0; } H(GetDrawEnv) { GetDrawEnv(HP(A0)); V0 = A0; }
H(ClearOTagR) { int n = A1, i; u32 a = A0; if (n > 0x8000 || (a & 0x1fffff) + n * 4u > 0x200000u) { static int k; if (k++ < 20) hle_log("ClearOTagR %x %x from %x\n", a, n, c->r[31]); V0 = a; return; } w32 *o = (w32 *)P(a); o[0] = 0xffffff; for (i = 1; i < n; i++, a += 4) o[i] = a & 0xffffff; V0 = A0; }
/* ---- sound chip: what touches its registers directly. The rest of the library is the translated one ---- */
int SpuClearReverbWorkArea(int); int _spu_rev_startaddr[10]; extern u16 _spu_tsa; u32 SpuWrite(u8 *, u32); void SpuSetKey(int, u32); void SpuInit(void);
#define V_TSA LIB__spu_tsa
#define V_AT(o) (LIB__spu_tsa + (o))                                    /* the library's variables lie in this order in all versions seen so far */
#define V_IDLE V_AT(0x1c)
#define V_CALL V_AT(0x20)
#define V_WAY V_AT(0x38)                                                /* 1 out of the chip's memory */
H(_spu_init) { SpuInit(); S16(V_TSA, 0x200); S32(V_AT(4), 0); S32(V_AT(8), 0); S32(V_AT(0xc), 2); S32(V_AT(0x10), 3); S32(V_AT(0x14), 8); S32(V_AT(0x18), 7); S32(V_IDLE, 1); S32(V_CALL, 0); S32(V_AT(0x24), 0); V0 = 0; }
H(SpuStart) { } H(_spu_Fw1ts) { }
#ifdef XFER_LATER                                                        /* game.h: the function that is told that the sound chip has the data may send the next piece itself: it is told of that one when it has returned, not from within */
static int s_xferDue, s_xferIn;
static void xfer_poll(void) { int n = 0; if (s_xferIn) return; s_xferIn = 1; while (s_xferDue && n++ < 64) { s_xferDue = 0; if (L32(V_CALL)) guest(L32(V_CALL), 0, 0); } s_xferIn = 0; }
#define XFER_DONE s_xferDue = 1; xfer_poll();
#else
#define XFER_DONE if (L32(V_CALL)) guest(L32(V_CALL), 0, 0);
#endif
H(_spu_t) { V0 = 0; if (A0 == 1) S32(V_WAY, 0); else if (A0 == 0) S32(V_WAY, 1); else if (A0 == 2) S16(V_TSA, A1 >> 3); else if (A0 == 3) { if (L32(V_WAY)) hle_log("sound memory read\n"); else { _spu_tsa = L16(V_TSA); snd_lock(); SpuWrite(P(A1), A2); snd_unlock(); } S32(V_IDLE, 1); XFER_DONE } }
H(SpuIsTransferCompleted) { S32(V_IDLE, 1); V0 = 1; }
H(SpuSetKey) { SpuSetKey(A0, A1); }
H(SpuClearReverbWorkArea) { int i; for (i = 0; i < 10; i++) _spu_rev_startaddr[i] = L32(LIB__spu_rev_startaddr + 4 * i); V0 = SpuClearReverbWorkArea(A0); }

/* ---- the game's own stack: so all it knows lies in variables, and a state can be saved and loaded from the thread's own stack while the game waits ---- */
static u32 s_stack[0x20000 / 4] __attribute__((aligned(16))), s_gameSp; static int s_ended; static NOSAVE u32 s_mainSp; static NOSAVE int s_ask, s_keyWas; void popup_open(int);
void co_switch(u32 *from, u32 to);
#if defined(__arm__)
__asm__(".text\n.arm\n.align 2\n.global co_switch\n.type co_switch, %function\nco_switch:\n stmfd sp!, {r4-r11, lr}\n str sp, [r0]\n mov sp, r1\n ldmfd sp!, {r4-r11, pc}\n");
enum { COREGS = 8 };
#else
__asm__(".text\n.global co_switch\nco_switch:\n mov 4(%esp), %eax\n mov 8(%esp), %ecx\n push %ebp\n push %ebx\n push %esi\n push %edi\n mov %esp, (%eax)\n mov %ecx, %esp\n pop %edi\n pop %esi\n pop %ebx\n pop %ebp\n ret\n");
enum { COREGS = 4 };
#endif
#ifndef PHONE
void hle_stacks(void) { int k; GAME_STACKS for (k = 1; k < (int)(sizeof s_stack / 4) && !s_stack[k]; k++) ; hle_log("stack: %d of %d bytes never used\n", k * 4, sizeof s_stack); }
#endif
#include "game.c"                                                       /* games/<name>/ */
static void game(void) { DYN(&s_c, LIB_ENTRY); s_ended = 1; for (;;) co_switch(&s_gameSp, s_mainSp); }
static void wantState(void) { int b = plat_buttons() & PAD_STATE, hit = g_stateKey || (b && !s_keyWas); s_keyWas = b; g_stateKey = 0; if (!hit || in_irq || s_mc) return; s_ask = 1; co_switch(&s_gameSp, s_mainSp); }
void hle_idle(void) { if (busy) { d_read_wait(); busy = 0; } }
#ifdef PHONE
extern char st_c0[], st_c1[]; void hle_code(char **a, char **b) { *a = st_c0; *b = st_c1; }
#else
void hle_code(char **a, char **b) { *a = *b = 0; }
#endif
void hle_stack(unsigned *low, unsigned *top) { *low = (u32)s_stack; *top = *low + sizeof s_stack; }
/* for the phone's log: the overlay or the game's place, and the piece of music */
const char *hle_where(int k) { static char m[8]; if (!k && g_novl > 1) return ovlName(); hle_sprintf(m, "%d", k ? disc_music() : game_where()); return m; }
int gt_run(const char *disc, const char *dir, int x) { static NOSAVE u8 h[2352]; u32 a, n, i; C *c = &s_c; (void)x; for (i = 0; dir[i] && i < sizeof g_dir - 1; i++) g_dir[i] = dir[i]; g_dir[i] = 0;
	disc_open(disc, dir); if (s_disc < 0) { hle_log("no disc image\n"); return 1; }
#ifdef ANYGAME
	if ((i = any_setup())) return i;
#endif
	game_sizes();
#ifdef JIT
	jit_init();
#endif
	gte_start(); gpu_init(); spu_init(); d_read(LIB_EXELBA * 2352, h, 2352); if (memcmp(h + 24, "PS-X EXE", 8) || *(w32 *)(h + 24 + 0x10) != LIB_ENTRY) { hle_log("not the disc " LIB_ID "\n"); return 2; }
	a = *(w32 *)(h + 24 + 0x18); n = *(w32 *)(h + 24 + 0x1c); discRead(LIB_EXELBA + 1, a, n >> 11);
	for (i = LIB_HWFROM; i < LIB_HWTO; i += 4) if (L32(i) >> 13 == 0x1f800000u >> 13 && (L32(i) & 0x1000 || !(L32(i) & 3))) S32(i, (0x80000000u + HWBASE) | (L32(i) & 0x1fff));       /* addresses of chip registers: see rec.py */
	game_start(); c->r[29] = LIB_STACK; { u32 *t = s_stack + sizeof s_stack / 4 - 8 - COREGS - 1; s_stack[0] = 0x51ac4; t[COREGS] = (u32)game; s_gameSp = (u32)t; }
#ifndef PHONE
	{ extern const char *g_filmTest; if (g_filmTest && game_film(g_filmTest)) return 0; }
#endif
	while (!s_ended) { co_switch(&s_mainSp, s_gameSp); if (s_stack[0] != 0x51ac4) { hle_log("stack too small\n"); return 3; } if (s_ask) { s_ask = 0; popup_open(game_where()); s_keyWas = plat_buttons() & PAD_STATE; game_sizes(); } } return 0; }
