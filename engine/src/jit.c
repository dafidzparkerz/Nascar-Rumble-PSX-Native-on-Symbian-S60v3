/* The translator on the phone: a function of the game (MIPS) becomes ARM11 code at its first call. No emulation loop: translated functions call each other directly, and Sony's library, picture, sound and geometry are the engine's native code.
   ARM registers: r11 the console's registers (C *), r10 its memory (g_ram), r4-r9 the function's six busiest console registers (r2, r3 too where nothing is called), r1 and lr pointers into the memory that are used again, r0 and r12 passing values.
   A value is in its ARM register ("valid", "dirty" when newer than C) or in C. Two flows are worked out for each function: tl, what is needed later at all by the console's calling rules (JIT_ABI), and al, what is needed in an ARM register before the next call. */
#include "rec.h"
#include "jit.h"
void hle_log(const char *f, ...); void *memset(void *, int, __SIZE_TYPE__); void *memcpy(void *, const void *, __SIZE_TYPE__);
#pragma clang section bss=".bss.ns" data=".data.ns"            /* none of it belongs to a save state: code once made stays where it is, for return addresses on the saved stack */
#ifndef HWK
#define HWK (0x80000000u | HWBASE)
#endif
enum { FUNS = 8192, HASH = 16384, WIN = 0x6000, MID = 0x1000, MAXI = 0x4000 };
typedef struct { u32 a, lo, hi, sum; u32 *code; int on; } Fun;
static Fun s_jfun[FUNS]; static int s_nf; static u32 s_tkey[HASH]; static u32 *s_thunk[HASH]; static u32 *s_buf, *s_end, *s_p, *s_th, *s_thEnd; static struct { u32 a; u32 *t; } s_dyn[1024];
#ifdef JITTIME                                                          /* phone: time spent on translating, for log.txt */
unsigned long long plat_us(void); u32 g_jitUs;
#else
#define plat_us() 0
u32 g_jitUs;
#endif
int g_jitFuns, g_jitWords, g_jitMips, g_jitAgain; static u32 s_tmp, *s_resolve, *s_dynStub;
#define RAM(a) (*(w32 *)(g_ram + ((a) & 0x1fffff)))
static int s16_(u32 w) { return (short)w; }

/* ================ ARM instructions ================ */
enum { AND, EOR, SUB, RSB, ADD, ADC, SBC, RSC, TST, TEQ, CMP, CMN, ORR, MOV, BIC, MVN }; enum { EQ, NE, CS, CC, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL_ }; enum { LSL, LSR, ASR };
static void e(u32 w) { *s_p++ = w; }
static int enc(u32 v) { int r; for (r = 0; r < 16; r++) { u32 x = r ? v << 2 * r | v >> (32 - 2 * r) : v; if (x < 256) return r << 8 | x; } return -1; }
static void rr(int op, int d, int n, int m) { e(0xe0000000u | op << 21 | (op >= TST && op <= CMN) << 20 | n << 16 | d << 12 | m); }
static void ri(int op, int d, int n, int i) { e(0xe2000000u | op << 21 | (op >= TST && op <= CMN) << 20 | n << 16 | d << 12 | i); }
static void sh(int d, int m, int ty, int n) { if (!n) { if (d != m) rr(MOV, d, 0, m); } else e(0xe1a00000u | d << 12 | n << 7 | ty << 5 | m); }
static struct { u32 v; int at; } s_lit[1100]; static int s_nlit; static u32 *s_first;
static void pool(void) { int i, j; for (i = 0; i < s_nlit; i++) { u32 *l = s_buf + s_lit[i].at; for (j = 0; j < i; j++) if (s_lit[j].v == s_lit[i].v && s_lit[j].at < 0) break; { u32 *w; if (j < i) w = s_buf + -s_lit[j].at; else { w = s_p; e(s_lit[i].v); } *l |= (u32)((char *)w - (char *)l - 8); s_lit[i].at = -(int)(w - s_buf); } } s_nlit = 0; }
static void poolNow(int room) { if (s_nlit && ((char *)s_p - (char *)s_first > 3500 - room || s_nlit > 900)) { u32 *b = s_p; e(0); pool(); *b = 0xea000000u | ((s_p - b - 2) & 0xffffff); } }
static void wide(int d, u32 v) { ri(MOV, d, 0, v & 255); ri(ORR, d, d, 12 << 8 | (v >> 8 & 255)); ri(ORR, d, d, 8 << 8 | (v >> 16 & 255)); ri(ORR, d, d, 4 << 8 | v >> 24); }
static void lit(int d, u32 v) { if (!s_nlit) s_first = s_p; s_lit[s_nlit].v = v; s_lit[s_nlit++].at = s_p - s_buf; e(0xe59f0000u | d << 12); }
static void con(int d, u32 v) { int i = enc(v), k; if (i >= 0) { ri(MOV, d, 0, i); return; } if ((i = enc(~v)) >= 0) { ri(MVN, d, 0, i); return; } for (k = 0; k < 32; k += 2) { u32 a = v & (255u << k); if ((i = enc(a)) >= 0 && (enc(v ^ a)) >= 0) { ri(MOV, d, 0, i); ri(ORR, d, d, enc(v ^ a)); return; } } lit(d, v); }
/* d = n + v, for a v of at most 17 bits */
static void addi(int d, int n, int v) { int op = v < 0 ? SUB : ADD; u32 u = v < 0 ? -v : v; int i = enc(u); if (!u) { if (d != n) rr(MOV, d, 0, n); } else if (i >= 0) ri(op, d, n, i); else { ri(op, d, n, enc(u & 0xff00)); if (u & 0xff) ri(op, d, d, u & 0xff); } }
/* kinds of memory access: 0 ldr 1 ldrb 2 ldrh 3 ldrsb 4 ldrsh 5 str 6 strb 7 strh */
static void mem(int k, int d, int n, int o) {
	u32 u = o < 0 ? -o : o, up = o < 0 ? 0 : 1u << 23; static const u32 h[8] = { 0, 0, 0xe15000b0u, 0xe15000d0u, 0xe15000f0u, 0, 0, 0xe14000b0u };
	if (k == 0 || k == 1 || k == 5 || k == 6) { if (u > 4095) { addi(12, n, o < 0 ? -(int)(u & ~4095u) : (int)(u & ~4095u)); n = 12; u &= 4095; } e((k == 0 ? 0xe5100000u : k == 1 ? 0xe5500000u : k == 5 ? 0xe5000000u : 0xe5400000u) | up | n << 16 | d << 12 | u); }
	else { if (u > 255) { addi(12, n, o < 0 ? -(int)(u & ~255u) : (int)(u & ~255u)); n = 12; u &= 255; } e(h[k] | up | n << 16 | d << 12 | (u >> 4) << 8 | (u & 15)); } }

/* ================ the function's instructions ================ */
enum { SEEN = 1, LAB = 2, SLOT = 4, TAB = 8 };
static u8 s_fl[WIN]; static u32 s_tl[WIN], s_al[WIN]; static u32 *s_at[WIN]; static u32 s_e; static int s_i0, s_i1, s_n; static struct { int at, n, t; } s_tab[64]; static int s_ntab, s_ntabw;
static struct { u32 *l; int t; } s_fix[16384]; static int s_nfix; static int s_ord;
static u32 A_(int i) { return s_e + (u32)(i - MID) * 4; } static int I_(u32 a) { int i = (int)(a - s_e) / 4 + MID; return (a & 3) || i < 0 || i >= WIN - 2 || (a & 0x1fffff) < 0x4000 || (a & 0x1fffff) > 0x1ffff8 ? -1 : i; }
static int isbr(u32 w) { int o = w >> 26; return o == 1 || (o >= 4 && o <= 7); }
static int okw(u32 w) { int o = w >> 26, f = w & 63; if (o == 0) return f < 44 && (0xcff0f0f33ddULL >> f & 1); if (o == 1) { int t = w >> 16 & 31; return t < 2 || t == 16 || t == 17; } return o < 16 || o == 16 || o == 18 || (o >= 32 && o <= 38) || (o >= 40 && o <= 43) || o == 46 || o == 50 || o == 58; }
static int inside(u32 t) { return I_(t) >= 0 && !jit_hook(t); }
/* the table behind "jr": see table() in tools/rec.py */
static int code_(u32 t) { return !(t & 3) && t >> 21 == s_e >> 21 && I_(t) >= 0 && okw(RAM(t)); }
static int table(u32 a, u32 *at) {
	int r = RAM(a) >> 21 & 31, lo = 0, have = 0, n = 0, k, i; u32 p, q, z; for (k = 1; k < 30; k++) { u32 w = RAM(a - 4 * k); int o = w >> 26; if (!have && o == 35 && (int)(w >> 16 & 31) == r) { lo = s16_(w); have = 1; } if (o == 11 && !n) n = w & 0xffff; } if (!have || !n || n > 1024) return 0;
	for (k = 1; k < 16; k++) { u32 w = RAM(a - 4 * k), t; int rg = w >> 16 & 31, add = 0; if (w >> 26 != 15) continue; for (q = a - 4 * k + 4; q < a; q += 4) { u32 v = RAM(q); if (v >> 26 == 9 && (int)(v >> 21 & 31) == rg) { add = s16_(v); break; } } t = (w << 16) + add + lo; for (i = 0; i < n && code_(RAM(t + 4 * i)); i++) ; if (i == n) { *at = t; return n; } }
	for (k = 1; k < 6; k++) { u32 w = RAM(a - 4 * k); int s; if (w >> 26 || (w & 63) != 33) continue; for (s = 0; s < 2; s++) { int rg = w >> (s ? 16 : 21) & 31; if (!rg) continue;
		for (p = a - 4 * k; p > a - 1600; p -= 4) { u32 v = RAM(p); if (v >> 26 == 9 && (int)(v >> 16 & 31) == rg && (v >> 21 & 31) != 29) { int r2 = v >> 21 & 31; for (z = p - 4; z > p - 80; z -= 4) { u32 y = RAM(z); if (y >> 26 == 15 && (int)(y >> 16 & 31) == r2) { u32 t = (y << 16) + s16_(v) + lo; for (i = 0; i < n && code_(RAM(t + 4 * i)); i++) ; if (i == n) { *at = t; return n; } break; } } break; } } } }
	return 0; }
static void walk(void) {
	static int st[4096]; int sp = 0, i; u32 t; memset(s_fl, 0, sizeof s_fl); s_i0 = s_i1 = MID; s_n = s_ntab = s_ntabw = 0; st[sp++] = MID; s_fl[MID] |= LAB;
#define GO(x) { int j_ = I_(x); if (j_ >= 0) { s_fl[j_] |= LAB; if (!(s_fl[j_] & SEEN) && sp < 4090) st[sp++] = j_; } }
#define SEE(x) { if (!(s_fl[x] & SEEN)) { s_fl[x] |= SEEN; s_n++; } if ((x) < s_i0) s_i0 = x; if ((x) > s_i1) s_i1 = x; }
	while (sp) { i = st[--sp]; while (i < WIN - 4 && !(s_fl[i] & SEEN) && s_n < MAXI) { u32 a = A_(i), w = RAM(a); int o = w >> 26, f = w & 63; SEE(i) if (!okw(w)) break;
		if (isbr(w)) { t = a + 4 + s16_(w) * 4; SEE(i + 1) s_fl[i + 1] |= SLOT; if (!(o == 1 && (w >> 20 & 1)) && inside(t)) GO(t) i += 2; s_fl[i] |= LAB; continue; }
		if (o == 2) { t = (a & 0xf0000000u) | (w & 0x3ffffff) << 2; SEE(i + 1) s_fl[i + 1] |= SLOT; if (t >= s_e && t < s_e + 0x8000 && inside(t)) GO(t) break; }
		if (o == 3 || (!o && f == 9)) { SEE(i + 1) s_fl[i + 1] |= SLOT; i += 2; s_fl[i] |= LAB; continue; }
		if (!o && f == 8) { SEE(i + 1) s_fl[i + 1] |= SLOT; if (w != 0x03e00008) { u32 at; int k, n = table(a, &at); if (n && s_ntab < 64 && (s_ntabw += n) < 8000) { s_tab[s_ntab].at = i; s_tab[s_ntab].n = n; s_tab[s_ntab++].t = at; s_fl[i] |= TAB; for (k = 0; k < n; k++) GO(RAM(at + 4 * k)) } } break; }
		i++; } } }

/* ---- what an instruction reads and writes ---- */
#define B(n) (1u << (n))
#define ALLR 0xfffffffeu
#if JIT_ABI
#define KEPT 0xf0ff0000u                                                /* s0-s7 gp sp fp ra: a call leaves them as they were (ra: read again) */
#define KEEP 0x70ff0000u
#define ARGS 0xf0ff00f0u
#define RETS 0xf0ff000cu
#else
#define KEPT 0u
#define KEEP 0u
#define ARGS ALLR
#define RETS ALLR
#endif
static u32 use(u32 w) { int o = w >> 26, f = w & 63; u32 s = B(w >> 21 & 31), t = B(w >> 16 & 31), u; if (!w) return 0; if (o == 0) u = f < 4 ? t : f < 8 ? s | t : f == 8 || f == 9 || f == 17 || f == 19 ? s : f == 16 || f == 18 || f == 12 || f == 13 ? 0 : s | t; else if (o == 1 || o == 6 || o == 7) u = s; else if (o == 4 || o == 5) u = s | t; else if (o >= 8 && o < 15) u = s; else if (o == 18) u = (w >> 25 & 1) || !(w >> 23 & 1) ? 0 : t; else if (o == 34 || o == 38 || (o >= 40 && o <= 46)) u = s | t; else if (o >= 32) u = s; else u = 0; return u & ALLR; }
static u32 def(u32 w) { int o = w >> 26, f = w & 63; u32 u = 0; if (o == 0) u = f == 8 || f == 12 || f == 13 || f == 17 || f == 19 || (f >= 24 && f < 28) ? 0 : B(w >> 11 & 31); else if (o >= 8 && o < 16) u = B(w >> 16 & 31); else if (o == 16) u = !(w >> 21 & 31) ? B(w >> 16 & 31) : 0; else if (o == 18) u = !(w >> 25 & 1) && !(w >> 23 & 1) ? B(w >> 16 & 31) : 0; else if (o >= 32 && o <= 38) u = B(w >> 16 & 31); return u & ALLR; }
static int tabOf(int i) { int k; for (k = 0; k < s_ntab; k++) if (s_tab[k].at == i) return k; return -1; }
static u32 liveAt(const u32 *l, int i, u32 none) { return i >= 0 && s_fl[i] & SEEN ? l[i] : none; }
static u32 s_bad;                                                       /* what a successor expects in C although another one wants it in its register */
static void after(int i, u32 w, u32 *tl, u32 *al) {                     /* what is needed behind the delay slot of the jump at i */
	u32 a = A_(i), t = a + 4 + s16_(w) * 4; int o = w >> 26, f = w & 63, k, j; s_bad = 0;
	if (isbr(w)) { if (o == 1 && (w >> 20 & 1)) { *tl = ARGS | liveAt(s_tl, i + 2, ARGS); *al = liveAt(s_al, i + 2, 0) & KEEP; } else { j = inside(t) ? I_(t) : -1; *tl = liveAt(s_tl, j, ARGS) | liveAt(s_tl, i + 2, ARGS); *al = liveAt(s_al, j, 0) | liveAt(s_al, i + 2, 0); s_bad = (liveAt(s_tl, j, ARGS) & ~liveAt(s_al, j, 0)) | (liveAt(s_tl, i + 2, ARGS) & ~liveAt(s_al, i + 2, 0)); } }
	else if (o == 2) { t = (a & 0xf0000000u) | (w & 0x3ffffff) << 2; j = inside(t) ? I_(t) : -1; *tl = liveAt(s_tl, j, ARGS); *al = liveAt(s_al, j, 0); }
	else if (o == 3 || (!o && f == 9)) { *tl = ARGS | (liveAt(s_tl, i + 2, ARGS) & KEPT); *al = liveAt(s_al, i + 2, 0) & KEEP; }
	else if (w == 0x03e00008) { *tl = RETS; *al = 0; }
	else if ((k = tabOf(i)) >= 0) { *tl = *al = 0; for (j = 0; j < s_tab[k].n; j++) { int x = I_(RAM(s_tab[k].t + 4 * j)); *tl |= liveAt(s_tl, x, ARGS); *al |= liveAt(s_al, x, 0); s_bad |= liveAt(s_tl, x, ARGS) & ~liveAt(s_al, x, 0); } }
	else { *tl = ARGS; *al = 0; } }
static int isjump(u32 w) { int o = w >> 26, f = w & 63; return isbr(w) || o == 2 || o == 3 || (!o && (f == 8 || f == 9)); }
static u32 link_(u32 w) { int o = w >> 26; return o == 3 || (o == 1 && (w >> 20 & 1)) ? B(31) : !o && (w & 63) == 9 ? B(w >> 11 & 31) & ALLR : 0; }
static void flows(void) {
	int i, ch = 1, n = 0; for (i = s_i0; i <= s_i1 + 2; i++) s_tl[i] = s_al[i] = 0;
	while (ch && n++ < 60) { ch = 0; for (i = s_i1; i >= s_i0; i--) if (s_fl[i] & SEEN) { u32 w = RAM(A_(i)), tl, al, u = use(w), d;
		if (!okw(w)) { tl = al = 0; } else if (isjump(w)) { u32 v = RAM(A_(i + 1)); if (isjump(v)) v = 0; after(i, w, &tl, &al); d = def(v); tl = (tl & ~d) | use(v); al = (al & ~d) | use(v); d = link_(w); tl = (tl & ~d) | u; al = (al & ~d) | u; }
		else { d = def(w); tl = (liveAt(s_tl, i + 1, ARGS) & ~d) | u; al = (liveAt(s_al, i + 1, 0) & ~d) | u; }
		if (tl != s_tl[i] || al != s_al[i]) { s_tl[i] = tl; s_al[i] = al; ch = 1; } } }
	if (ch) for (i = s_i0; i <= s_i1; i++) s_tl[i] = ALLR; }

/* A loop that calls functions, or only reads places that stay the same, may be waiting for an interrupt: jit_spin() lets the clock go on there now and then */
static int spins(int j, int i) {
#ifdef JIT_SPIN
	int k, call = 0, st = 0, ld = 0; u32 d = 0, lu = 0; if (j < 0 || j > i || !(s_fl[j] & SEEN)) return 0; for (k = j; k <= i + 1; k++) if (s_fl[k] & SEEN) { u32 w = RAM(A_(k)); int o = w >> 26; if (o == 3 || (!o && (w & 63) == 9)) call = 1; if ((o >= 40 && o <= 46) || o == 58) st = 1; if (o == 15) lu |= def(w); else if (!(o == 9 && (w >> 21 & 31) == (w >> 16 & 31) && lu & def(w))) d |= def(w); }
	if (call) return 1; if (st) return 0; for (k = j; k <= i + 1; k++) if (s_fl[k] & SEEN) { u32 w = RAM(A_(k)); int o = w >> 26; if (o >= 32 && o <= 38 && !(d >> (w >> 21 & 31) & 1)) ld = 1; } return ld;
#else
	return 0;
#endif
}
static int spinAt(int i, u32 w) { u32 t; if (isbr(w) && !(w >> 26 == 1 && (w >> 20 & 1))) t = A_(i) + 4 + s16_(w) * 4; else if (w >> 26 == 2) t = (A_(i) & 0xf0000000u) | (w & 0x3ffffff) << 2; else return 0; return inside(t) && spins(I_(t), i); }

/* A function that loads its stack pointer changes to another task of the game, or jumps out of a call: jit_in() and jit_out() (engine/any/bios.c) */
static int s_swi; static void findSwitch(void) { int i; s_swi = 0;
#ifdef JIT_SPIN
	for (i = s_i0; i <= s_i1; i++) if (s_fl[i] & SEEN) { u32 w = RAM(A_(i)); int o = w >> 26, f = w & 63, d = w >> 11 & 31, s = w >> 21 & 31, t = w >> 16 & 31; if ((o == 35 && t == 29) || (!o && (f == 33 || f == 37) && d == 29 && ((!t && s && s < 29) || (!s && t && t < 29)))) s_swi = 1; }
#endif
}

/* ================ registers ================ */
static signed char s_r[32]; static u32 s_fixed, s_wr, s_val, s_dty, s_k, s_kd, s_kv[32]; static int s_leaf, s_push; static struct { u32 key; int age; } s_ptr[2]; static const u8 KP[2] = { 1, 14 }; static int s_age;
static u32 s_after;                                                     /* tl behind the instruction being made */
static void choose(void) {
	static u32 cnt[32]; static u8 dep[WIN]; int i, k, n, max; memset(cnt, 0, sizeof cnt); memset(dep + s_i0, 0, s_i1 - s_i0 + 1); s_wr = 0; findSwitch(); s_leaf = !s_swi;
	for (i = s_i0; i <= s_i1; i++) if (s_fl[i] & SEEN) { u32 w = RAM(A_(i)); int o = w >> 26, f = w & 63, j = -1; if (!okw(w)) { s_leaf = 0; continue; }
		if (isbr(w)) { u32 t = A_(i) + 4 + s16_(w) * 4; if (o == 1 && (w >> 20 & 1)) s_leaf = 0; else if (inside(t)) j = I_(t); else s_leaf = 0; } else if (o == 2) { u32 t = (A_(i) & 0xf0000000u) | (w & 0x3ffffff) << 2; if (inside(t)) j = I_(t); if (j < 0 || !(s_fl[j] & SEEN)) s_leaf = 0; }
		if (isjump(w) && spinAt(i, w)) s_leaf = 0; if (o == 3 || (!o && (f == 9 || f == 26 || f == 27 || f == 12 || f == 13 || (f == 8 && w != 0x03e00008 && !(s_fl[i] & TAB)))) || o == 34 || o == 38 || o == 42 || o == 46 || (o == 18 && ((w >> 25 & 1) || (w >> 11 & 31) == 15 || (w >> 11 & 31) >= 28)) || ((o == 50 || o == 58) && ((w >> 16 & 31) == 15 || (w >> 16 & 31) >= 28))) s_leaf = 0;
		if (j >= s_i0 && j <= i) for (k = j; k <= i; k++) if (dep[k] < 3) dep[k]++; }
	for (i = s_i0; i <= s_i1; i++) if (s_fl[i] & SEEN) { u32 w = RAM(A_(i)), u, d, m = 1u << 3 * dep[i]; if (!okw(w)) continue; u = use(w); d = def(w) | link_(w); s_wr |= d; if (!(w >> 26) && (w & 63) >= 32 && (w >> 16 & 31) == (w >> 21 & 31)) cnt[w >> 21 & 31] += m; for (k = 1; k < 32; k++) if ((u | d) >> k & 1) cnt[k] += m * ((u >> k & 1) + (d >> k & 1)); }
	memset(s_r, 0, sizeof s_r); s_fixed = 0; max = s_leaf ? 8 : 6; { static const u8 R[8] = { 4, 5, 6, 7, 8, 9, 2, 3 }, RL[8] = { 2, 3, 4, 5, 6, 7, 8, 9 }; s_push = 0; for (n = 0; n < max; n++) { int b = 0; for (k = 1; k < 32; k++) if (cnt[k] > cnt[b]) b = k; if (!b || cnt[b] < 3) break; cnt[b] = 0; s_r[b] = s_leaf ? RL[n] : R[n]; s_fixed |= B(b); if (s_r[b] >= 4) s_push |= 1 << s_r[b]; } } }
static void forget(void) { s_ptr[0].key = s_ptr[1].key = 0; }
static void unptr(int n) { if (s_ptr[0].key == (0x100u | n)) s_ptr[0].key = 0; if (s_ptr[1].key == (0x100u | n)) s_ptr[1].key = 0; }
/* the value of register n in an ARM register: its own, or t */
static int get(int n, int t) {
	if (!n) { ri(MOV, t, 0, 0); return t; }
	if (s_r[n]) { if (!(s_val & B(n))) { if (s_k & B(n)) { con(s_r[n], s_kv[n]); if (s_kd & B(n)) s_dty |= B(n); s_kd &= ~B(n); } else mem(0, s_r[n], 11, 4 * n); s_val |= B(n); } return s_r[n]; }
	if (s_k & B(n)) { con(t, s_kv[n]); return t; } mem(0, t, 11, 4 * n); return t; }
static int into(int n, int t) { return s_r[n] ? s_r[n] : t; }
static void put(int n, int r) { if (!n) return; unptr(n); s_k &= ~B(n); s_kd &= ~B(n); if (s_r[n]) { if (r != s_r[n]) rr(MOV, s_r[n], 0, r); s_val |= B(n); s_dty |= B(n); } else if (s_after & B(n)) mem(5, r, 11, 4 * n); }
static void putk(int n, u32 v) { if (!n) return; unptr(n); s_k |= B(n); s_kd |= B(n); s_kv[n] = v; s_val &= ~B(n); s_dty &= ~B(n); }
/* before a jump: what is needed later (tl) but not in ARM registers behind it goes to C, what is (al) gets into its register. Uses r12 only and leaves the flags alone */
static void settle(u32 tl, u32 al) { int n; al &= s_fixed & tl; for (n = 1; n < 32; n++) { u32 b = B(n);
		if (al & b) { if (!(s_val & b)) get(n, 12); if (s_dty & s_bad & b) mem(5, s_r[n], 11, 4 * n); continue; }
		if (s_kd & b) { if (tl & b) { int r = 12; if (s_val & b) r = s_r[n]; else con(12, s_kv[n]); mem(5, r, 11, 4 * n); } s_kd &= ~b; } else if (s_dty & b) { if (tl & b) mem(5, s_r[n], 11, 4 * n); s_dty &= ~b; } } }
static void store(u32 tl) { int n; for (n = 1; n < 32; n++) { u32 b = B(n); if (s_kd & b) { if (tl & b) { con(12, s_kv[n]); mem(5, 12, 11, 4 * n); } s_kd &= ~b; } else if (s_dty & b) { if (tl & b) mem(5, s_r[n], 11, 4 * n); s_dty &= ~b; } } }
static void meet(int i) { s_bad = 0; settle(s_tl[i], s_al[i]); }
static void fresh(int i) { s_val = s_al[i] & s_fixed & s_tl[i]; s_dty = s_val & s_wr; s_k = s_kd = 0; forget(); }
static void called(void) { s_val &= KEEP; s_dty = 0; s_k = s_kd = 0; forget(); }
/* pointer registers */
static int ptr(u32 key, int *isnew) { int i = s_ptr[0].key == key ? 0 : s_ptr[1].key == key ? 1 : -1; *isnew = i < 0; if (i < 0) i = s_ptr[0].age < s_ptr[1].age ? 0 : 1; s_ptr[i].key = key; s_ptr[i].age = ++s_age; return KP[i]; }
static void ldst(int k, int d, int base, int off) {
	int w, p; if (!base || s_k & B(base)) { u32 a = ((base ? s_kv[base] : 0) + off) & 0x1fffff, m = k == 0 || k == 1 || k == 5 || k == 6 ? 0xfff : 0xff, h = a & ~0xfffu, l = a & 0xfff; p = ptr(0x80000000u | h, &w); if (w) { if (!h) rr(MOV, p, 0, 10); else { int c = enc(h); if (c >= 0) ri(ADD, p, 10, c); else { ri(ADD, p, 10, enc(h & 0xff000)); ri(ADD, p, p, enc(h & 0x100000)); } } } (void)m; mem(k, d, p, l); return; }
	p = ptr(0x100u | base, &w); if (w) { int r = get(base, 12); sh(p, r, LSL, 11); e(0xe0800000u | 10 << 16 | p << 12 | 11 << 7 | LSR << 5 | p); } mem(k, d, p, off); }
static void callc(const void *f) { lit(12, (u32)f); e(0xe12fff3cu); forget(); }             /* a C function: r0-r3, r12, lr are gone, the game's registers stay */
static int gtep(void) { int w, p = ptr(0x200, &w); if (w) lit(p, (u32)&g_gte); return p; }

/* ================ one instruction (no jump) ================ */
static u32 c_lwl(u32 p, u32 r) { return LWL(p, r); } static u32 c_lwr(u32 p, u32 r) { return LWR(p, r); } static void c_swl(u32 p, u32 r) { SWL(p, r); } static void c_swr(u32 p, u32 r) { SWR(p, r); } static void c_div(C *c, s32 a, s32 b) { rdiv(c, a, b); } static void c_divu(C *c, u32 a, u32 b) { rdivu(c, a, b); }
static void w15(u32 v) { GTE_D15(v); } static void w28(u32 v) { GTE_D28(v); } static void w30(u32 v) { GTE_D30(v); } static u32 r28(void) { return GTE_RD28(); } static u32 r31(void) { return GTE_RD31(); }
static void gset(int n, int r) { if (n == 15) { if (r) rr(MOV, 0, 0, r); callc(w15); } else if (n == 28) { if (r) rr(MOV, 0, 0, r); callc(w28); } else if (n == 29 || n == 31) ; else { int p = gtep(); if (n == 1 || n == 3 || n == 5 || (n >= 8 && n <= 11)) { e(0xe6bf0070u | 0 << 12 | r); r = 0; } else if (n == 7 || (n >= 16 && n <= 19)) { e(0xe6ff0070u | 0 << 12 | r); r = 0; } mem(5, r, p, 4 * n); } }       /* sxth, uxth */
static int gget(int n, int d) { if (n == 28 || n == 29) { callc(r28); return 0; } if (n == 31) { callc(r31); return 0; } if (n == 15) n = 14; { int p = gtep(); mem(0, d, p, 4 * n); } return d; }
static int cmpk(int s, int v) { int i = enc(v); if (i >= 0) { ri(CMP, 0, s, i); return 1; } if (v < 0 && (i = enc(-v)) >= 0) { ri(CMN, 0, s, i); return 1; } con(12, v); rr(CMP, 0, s, 12); return 1; }
/* slt and its kin: the compare; returns the condition */
static int slt(u32 w) { int o = w >> 26, s = w >> 21 & 31, t = w >> 16 & 31, a; if (!o) { if (!t) { a = get(s, 0); ri(CMP, 0, a, 0); } else { int b; a = get(s, 0); b = get(t, 12); rr(CMP, 0, a, b); } return (w & 63) == 42 ? LT : CC; } a = get(s, 0); cmpk(a, s16_(w)); return o == 10 ? LT : CC; }
static void setc(int d, int c) { ri(MOV, d, 0, 0); e(0x03a00001u | (u32)c << 28 | d << 12); }
static int flagsafe(u32 w) { int o = w >> 26, f = w & 63; return !(!o && (f == 42 || f == 43 || f == 26 || f == 27 || f == 12 || f == 13)) && o != 10 && o != 11 && o != 34 && o != 38 && o != 42 && o != 46 && !(o == 18) && !(o == 50 || o == 58); }
static void op(u32 a, u32 w) {
	int o = w >> 26, s = w >> 21 & 31, t = w >> 16 & 31, d = w >> 11 & 31, h = w >> 6 & 31, f = w & 63, im = s16_(w), x, y, z; u32 u = w & 0xffff; if (!w) return;
	if (!okw(w)) { con(0, a); callc(BRK); return; }
	if (!o) switch (f) {
		case 0: case 2: case 3: if (!d) return; if (s_k & B(t) || !t) { u32 v = t ? s_kv[t] : 0; putk(d, !f ? v << h : f == 2 ? v >> h : (u32)((s32)v >> h)); return; } x = get(t, 0); y = into(d, 0); if (!h && s_r[d]) { rr(MOV, y, 0, x); } else if (h) sh(y, x, !f ? LSL : f == 2 ? LSR : ASR, h); else y = x; put(d, y); return;
		case 4: case 6: case 7: if (!d) return; x = get(s, 12); ri(AND, 12, x, 31); x = get(t, 0); y = into(d, 0); e(0xe1a00010u | y << 12 | 12 << 8 | (f == 4 ? LSL : f == 6 ? LSR : ASR) << 5 | x); put(d, y); return;
		case 12: case 13: con(0, a); callc(BRK); return;
		case 16: case 18: if (!d) return; y = into(d, 0); mem(0, y, 11, f == 16 ? 128 : 132); put(d, y); return;
		case 17: case 19: x = get(s, 0); mem(5, x, 11, f == 17 ? 128 : 132); return;
		case 24: case 25: x = get(s, 0); y = get(t, 12); e((f == 24 ? 0xe0c00090u : 0xe0800090u) | 12 << 16 | 0 << 12 | y << 8 | x); mem(5, 0, 11, 132); mem(5, 12, 11, 128); return;
		case 26: case 27: x = get(s, 0); if (x != 1) rr(MOV, 1, 0, x); forget(); y = get(t, 2); if (y != 2) rr(MOV, 2, 0, y); rr(MOV, 0, 0, 11); callc(f == 26 ? (void *)c_div : (void *)c_divu); return;
		case 42: case 43: if (!d) return; x = slt(w); y = into(d, 0); setc(y, x); put(d, y); return;
		default: if (!d) return; if ((!s || s_k & B(s)) && (!t || s_k & B(t))) { u32 p = s ? s_kv[s] : 0, q = t ? s_kv[t] : 0; putk(d, f < 34 ? p + q : f < 36 ? p - q : f == 36 ? p & q : f == 37 ? p | q : f == 38 ? p ^ q : ~(p | q)); return; }
			if (f == 36 && (!s || !t)) { putk(d, 0); return; } y = into(d, 0);
			if ((f == 32 || f == 33 || f == 37 || f == 38) && (!s || !t)) { x = get(s ? s : t, 0); if (s_r[d]) { rr(MOV, y, 0, x); put(d, y); } else put(d, x); return; }
			if (f == 34 || f == 35) { if (!t) { x = get(s, 0); if (x != y) rr(MOV, y, 0, x); put(d, y); return; } if (!s) { x = get(t, 0); ri(RSB, y, x, 0); put(d, y); return; } }
			if (f == 39 && (!s || !t)) { x = get(s ? s : t, 0); rr(MVN, y, 0, x); put(d, y); return; }
			if ((f == 32 || f == 33 || (f == 34 || f == 35)) && s_k & B(t) && enc(s_kv[t]) >= 0) { x = get(s, 0); ri(f < 34 ? ADD : SUB, y, x, enc(s_kv[t])); put(d, y); return; }
			x = get(s, 0); z = s == t ? x : get(t, 12); if (f == 39) { rr(ORR, y, x, z); rr(MVN, y, 0, y); } else rr(f < 34 ? ADD : f < 36 ? SUB : f == 36 ? AND : f == 37 ? ORR : EOR, y, x, z); put(d, y); return; }
	switch (o) {
	case 8: case 9: if (!t) return; if (!s || s_k & B(s)) { putk(t, (s ? s_kv[s] : 0) + im); return; } x = get(s, 0); y = into(t, 0); { int q; if (s == t && im && (q = s_ptr[0].key == (0x100u | s) ? 0 : s_ptr[1].key == (0x100u | s) ? 1 : -1) >= 0 && 0) (void)q; } if (!im && !s_r[t]) y = x; else addi(y, x, im); put(t, y); return;
	case 10: case 11: if (!t) return; x = slt(w); y = into(t, 0); setc(y, x); put(t, y); return;
	case 12: case 13: case 14: if (!t) return; if (!s || s_k & B(s)) { u32 v = s ? s_kv[s] : 0; putk(t, o == 12 ? v & u : o == 13 ? v | u : v ^ u); return; } x = get(s, 0); y = into(t, 0);
		if (o == 12) { if (u == 0xffff) e(0xe6ff0070u | y << 12 | x); else if (enc(u) >= 0) ri(AND, y, x, enc(u)); else if (enc(~u & 0xffff) >= 0) { e(0xe6ff0070u | y << 12 | x); ri(BIC, y, y, enc(~u & 0xffff)); } else { con(12, u); rr(AND, y, x, 12); } }
		else { int q = o == 13 ? ORR : EOR; if (enc(u) >= 0) ri(q, y, x, enc(u)); else { ri(q, y, x, enc(u & 0xff00)); ri(q, y, y, u & 0xff); } } put(t, y); return;
	case 15: putk(t, u == 0x1f80 || u == 0x9f80 ? HWK : u << 16); return;
	case 32: case 33: case 35: case 36: case 37: if (!t) return; y = into(t, 0); ldst(o == 35 ? 0 : o == 36 ? 1 : o == 37 ? 2 : o == 32 ? 3 : 4, y, s, im); put(t, y); return;
	case 40: case 41: case 43: { int k = o == 43 ? 5 : o == 40 ? 6 : 7; x = get(t, 0); ldst(k, x, s, im); return; }
	case 34: case 38: case 42: case 46: x = get(t, 2); if (x != 2) rr(MOV, 2, 0, x); x = get(s, 0); addi(0, x, im); rr(MOV, 1, 0, 2); callc(o == 34 ? (void *)c_lwl : o == 38 ? (void *)c_lwr : o == 42 ? (void *)c_swl : (void *)c_swr); if (o < 40 && t) put(t, 0); return;
	case 50: ldst(0, 0, s, im); gset(t, 0); return;
	case 58: x = gget(t, 0); ldst(5, x, s, im); return;
	case 18: if (w >> 25 & 1) { void (*g)(void) = jit_gte(w & 0x1ffffff); if (g) callc(g); else { con(0, w & 0x1ffffff); callc(jit_gteAny); } return; }
		if (s == 0) { if (!t) return; y = into(t, 0); x = gget(d, y); put(t, x); } else if (s == 2) { int p; if (!t) return; y = into(t, 0); p = gtep(); mem(0, y, p, 128 + 4 * d); put(t, y); } else if (s == 4) { x = get(t, 0); gset(d, x); } else if (s == 6) { int p; x = get(t, 0); p = gtep(); mem(5, x, p, 128 + 4 * d); } return;
	case 16: if (!s && t) putk(t, 0); return; } }

#ifdef JIT_SPIN
void jit_spin(C *c);
static void spinCheck(void) { u32 *l; int n; e(0xe59bc000u | 136); e(0xe25cc001u); e(0xe58bc000u | 136); l = s_p; e(0); for (n = 1; n < 32; n++) { if (s_kd & B(n)) { con(12, s_kv[n]); mem(5, 12, 11, 4 * n); } else if (s_dty & B(n)) mem(5, s_r[n], 11, 4 * n); } rr(MOV, 0, 0, 11); callc(jit_spin); *l = 0x5a000000u | ((s_p - l - 2) & 0xffffff); forget(); }        /* ldr, subs, str, bpl */
#else
static void spinCheck(void) { }
#endif
/* ================ jumps ================ */
static void br(int c, int t) { s_fix[s_nfix].l = s_p; s_fix[s_nfix++].t = t; e(0x0a000000u | (u32)c << 28); }
static u32 *thunk(u32 a); void jit_in(C *c), jit_out(u32 to, C *c);
static void bl(const u32 *t) { e(0xeb000000u | ((t - s_p - 2) & 0xffffff)); }
static void leave(void) { e(0xe8bd8000u | s_push); }
static void tail(u32 t) { store(ARGS); bl(thunk(t)); leave(); }
static void go(int c, u32 t, int i) { if (i >= 0 && s_fl[i] & SEEN) br(c, i); else { u32 *l = 0; if (c != AL_) { l = s_p; e(0); } bl(thunk(t)); leave(); if (l) *l = 0x0a000000u | (u32)(c ^ 1) << 28 | ((s_p - l - 2) & 0xffffff); } }
static void jump(int i, u32 w, int fused) {
	u32 a = A_(i), v = RAM(a + 4), t, tl, al, dv = def(v), lk = link_(w); int o = w >> 26, f = w & 63, s = w >> 21 & 31, rt = w >> 16 & 31, c, r, j, k; if (isjump(v)) { con(0, a); callc(BRK); v = dv = 0; } if (!fused && spinAt(i, w)) spinCheck(); after(i, w, &tl, &al); s_after = tl;
	if (isbr(w) && !(o == 1 && (w >> 20 & 1))) {
		t = a + 4 + s16_(w) * 4; j = inside(t) ? I_(t) : -1; k = !(dv & use(w));
		if (fused) { c = o == 4 ? fused - 1 ^ 1 : fused - 1; op(a + 4, v); goto have; }                       /* the compare of the slt before is still good */
		if ((o == 4 || o == 5) && s == rt) { op(a + 4, v); if (o == 4) { settle(tl, al); go(AL_, t, j); return; } c = AL_ + 1; goto none; }
		if (!k && !flagsafe(v)) { r = get(s, 0); if (o == 4 || o == 5) { int q = get(rt, 12); rr(SUB, 0, r, q); r = 0; } lit(12, (u32)&s_tmp); mem(5, r, 12, 0); op(a + 4, v); lit(12, (u32)&s_tmp); mem(0, 0, 12, 0); ri(CMP, 0, 0, 0); }
		else { if (k) op(a + 4, v); r = get(s, 0); if ((o == 4 || o == 5) && rt) { int q = get(rt, 12); rr(CMP, 0, r, q); } else ri(CMP, 0, r, 0); if (!k) op(a + 4, v); }
		c = o == 4 ? EQ : o == 5 ? NE : o == 6 ? LE : o == 7 ? GT : rt & 1 ? GE : LT;
	have: settle(tl, al); go(c, t, j);
	none: if (c > AL_) settle(tl, al); if (!(s_fl[i + 2] & SEEN)) go(AL_, a + 8, -1); else if (s_fl[i + 1] & LAB) br(AL_, i + 2); return; }
	if (o == 1) { u32 *l; r = get(s, 0); lit(12, (u32)&s_tmp); mem(5, r, 12, 0); putk(31, a + 8); op(a + 4, v); store(tl); lit(12, (u32)&s_tmp); mem(0, 0, 12, 0); ri(CMP, 0, 0, 0); l = s_p; e(0); bl(thunk(a + 4 + s16_(w) * 4)); *l = 0x0a000000u | (u32)(rt & 1 ? LT : GE) << 28 | ((s_p - l - 2) & 0xffffff); called(); s_val = 0; }
	else if (o == 2) { t = (a & 0xf0000000u) | (w & 0x3ffffff) << 2; j = inside(t) ? I_(t) : -1; op(a + 4, v); settle(tl, al); go(AL_, t, j); return; }
	else if (o == 3) { putk(31, a + 8); op(a + 4, v); settle(tl, al); store(tl); bl(thunk((a & 0xf0000000u) | (w & 0x3ffffff) << 2)); called(); }
	else if (s_swi && !o && f == 8 && tabOf(i) < 0) { r = get(s, 0); lit(12, (u32)&s_tmp); mem(5, r, 12, 0); op(a + 4, v); store(ALLR); lit(12, (u32)&s_tmp); mem(0, 0, 12, 0); rr(MOV, 1, 0, 11); callc(jit_out); leave(); return; }
	else if (w == 0x03e00008) { op(a + 4, v); store(tl); leave(); return; }
	else { int early = (dv | lk) >> s & 1; if (early) { r = get(s, 0); lit(12, (u32)&s_tmp); mem(5, r, 12, 0); } for (k = 1; k < 32; k++) if (lk >> k & 1) putk(k, a + 8); op(a + 4, v); if (early) { lit(0, (u32)&s_tmp); mem(0, 0, 0, 0); } else { r = get(s, 0); if (r) rr(MOV, 0, 0, r); }
		settle(tl, al); if (f == 9) { store(tl); bl(s_dynStub); called(); }
		else if ((k = tabOf(i)) >= 0) { int lo = WIN, hi = 0, q, n = s_tab[k].n; for (j = 0; j < n; j++) { q = I_(RAM(s_tab[k].t + 4 * j)); if (q < lo) lo = q; if (q > hi) hi = q; } if (s_nlit) poolNow(4000); wide(12, A_(lo)); rr(SUB, 0, 0, 12); wide(12, (hi - lo + 1) * 4); rr(CMP, 0, 0, 12); e(0x379ff000u); { u32 *b = s_p; e(0); for (q = lo; q <= hi; q++) { int m; for (m = 0; m < n && I_(RAM(s_tab[k].t + 4 * m)) != q; m++) ; if (m < n) { s_fix[s_nfix].l = s_p; s_fix[s_nfix++].t = q | 0x10000; } e(m < n ? 0 : (u32)b); } *b = 0xea000000u | ((s_p - b - 2) & 0xffffff); } con(0, a); callc(BRK); leave(); return; }          /* ldrcc pc, [pc, r0] */
		else { store(tl); bl(s_dynStub); leave(); return; } }
	if (!(s_fl[i + 2] & SEEN)) go(AL_, a + 8, -1); else if (s_fl[i + 1] & LAB) { meet(i + 2); br(AL_, i + 2); s_ord = 1; } }

/* ================ a whole function ================ */
static u32 sum(u32 lo, u32 hi) { u32 s = hi - lo, a; for (a = lo; a < hi; a += 4) s = (s << 5 | s >> 27) + RAM(a); return s; }
static u32 *make(u32 a, Fun *fn) {
	int i, k; u32 *start, *b; s_e = a; if (s_end - s_p < 0x20000) { hle_log("translator: memory full\n"); jit_full(); } walk(); flows(); choose(); s_nfix = s_nlit = 0; start = s_p; for (i = k = 0; i < 12; i++) k += s_push >> i & 1; if (!(k & 1)) { for (i = 4; i < 10 && s_push >> i & 1; i++) ; s_push |= 1 << (i < 10 ? i : 3); }
	e(0xe92d4000u | s_push); s_val = s_dty = s_k = s_kd = 0; forget(); if (s_swi) { rr(MOV, 0, 0, 11); callc(jit_in); } if (s_i0 != MID) { meet(MID); br(AL_, MID); }
	{ int open = s_i0 == MID, first = 1; for (i = s_i0; i <= s_i1; i++) { u32 w, pc = A_(i); int fused = 0, fl = s_fl[i]; if (!(fl & SEEN)) continue; if ((fl & SLOT) && !(fl & LAB)) continue; w = RAM(pc); poolNow(0);
		if (fl & LAB) { if (open && !(first && i == MID && s_i0 == MID)) meet(i); else if (first && i == MID && s_i0 == MID) meet(i); s_at[i] = s_p; fresh(i); } first = 0; open = 1; s_ord = 0;
		if (!okw(w)) { op(pc, w); leave(); open = 0; continue; }
		if (isjump(w)) { jump(i, w, 0); open = !(w >> 26 == 2 || (!(w >> 26) && (w & 63) == 8) || (w >> 26 == 4 && (w >> 21 & 31) == (w >> 16 & 31)) || (s_fl[i + 1] & LAB)); if (!(s_fl[i + 2] & SEEN)) open = 0; continue; }
		/* slt and a branch on its result */
		{ int o = w >> 26, d = o ? w >> 16 & 31 : w >> 11 & 31; u32 n = RAM(pc + 4), v = RAM(pc + 8); if (d && (o == 10 || o == 11 || (!o && ((w & 63) == 42 || (w & 63) == 43))) && s_fl[i + 1] & SEEN && !(s_fl[i + 1] & (LAB | SLOT)) && (n >> 26 == 4 || n >> 26 == 5) && (n >> 21 & 31) == (u32)d && !(n >> 16 & 31) && !isjump(v) && okw(v) && flagsafe(v) && !spinAt(i + 1, n)) {
			u32 tl, al; after(i + 1, n, &tl, &al); s_after = s_tl[i + 1]; fused = slt(w) + 1; if ((tl | use(v)) & B(d)) { int y = into(d, 0); setc(y, fused - 1); s_after = ALLR; put(d, y); } else { unptr(d); s_k &= ~B(d); s_kd &= ~B(d); s_dty &= ~B(d); s_val &= ~B(d); } i++; jump(i, n, fused); open = !(s_fl[i + 1] & LAB) && s_fl[i + 2] & SEEN; continue; } }
		s_after = s_fl[i + 1] & SEEN ? s_tl[i + 1] : ARGS; op(pc, w); if (!(s_fl[i + 1] & SEEN)) { tail(pc + 4); open = 0; } } }
	pool(); for (i = 0; i < s_nfix; i++) { u32 *l = s_fix[i].l, *t = s_at[s_fix[i].t & 0xffff]; if (s_fix[i].t & 0x10000) *l = (u32)t; else *l |= (t - l - 2) & 0xffffff; }
	fn->lo = A_(s_i0); fn->hi = A_(s_i1 + 1); b = s_p; g_jitFuns++; g_jitWords += b - start; g_jitMips += s_n; plat_imb(start, b); return start; }

/* ================ finding functions ================ */
/* A thunk stands for a console address; every call goes there. Translated: "b code". A function of the engine: "mov r0, r11; ldr pc, =f". Not known yet: "mov r12, pc; b resolve" */
static int slot(u32 a) { int h = (a >> 2) * 40503u >> 4 & (HASH - 1); while (s_tkey[h] && s_tkey[h] != a) h = (h + 1) & (HASH - 1); return h; }
static void unknown(u32 *t) { t[0] = 0xe1a0c00fu; t[1] = 0xea000000u | ((s_resolve - (t + 1) - 2) & 0xffffff); plat_imb(t, t + 2); }
static u32 *thunk(u32 a) { int h; u32 *t, m = a & 0x1fffffff; if (m >= 0x10000 && m < 0x800000 && (a >> 29 == 0 || a >> 29 == 4 || a >> 29 == 5)) a = (m & 0x1fffff) | 0x80000000u; h = slot(a); if (s_tkey[h]) return s_thunk[h]; if (s_th + 4 > s_thEnd) { hle_log("translator: too many functions\n"); jit_full(); } t = s_th; s_th += 4; s_tkey[h] = a; s_thunk[h] = t; t[2] = a; t[3] = 0; unknown(t); plat_imb(t, t + 4); return t; }
static void bind(u32 *t) {
	u32 a = t[2] & ~1u; JitFn h = t[2] & 1 ? 0 : jit_hook(a); int i; if (h) { t[3] = (u32)h; t[0] = 0xe1a0000bu; t[1] = 0xe59ff000u; plat_imb(t, t + 4); return; }
	if ((a & 3) || !jit_isCode(a) || !okw(RAM(a))) { t[3] = (u32)jit_none; t[0] = 0xe1a0000bu; t[1] = 0xe59ff000u; plat_imb(t, t + 4); return; }
	for (i = 0; i < s_nf; i++) if (s_jfun[i].a == a && sum(s_jfun[i].lo, s_jfun[i].hi) == s_jfun[i].sum) { g_jitAgain++; break; }                   /* the same program has come back to its place */
	if (i == s_nf) { u32 *c; if (s_nf >= FUNS) jit_full(); { u32 t0 = (u32)plat_us(); c = make(a, &s_jfun[i]); g_jitUs += (u32)plat_us() - t0; } s_jfun[i].a = a; s_jfun[i].code = c; s_jfun[i].sum = sum(s_jfun[i].lo, s_jfun[i].hi); s_nf++; }
	s_jfun[i].on = 1; t[0] = 0xea000000u | ((s_jfun[i].code - t - 2) & 0xffffff); plat_imb(t, t + 1); }
u32 *jit_bind(u32 *t) { bind(t); return t; }
u32 *jit_find(u32 a) { u32 *t = thunk(a); int k = a >> 2 & 1023; s_dyn[k].a = a; s_dyn[k].t = t; return t; }
static void unbind(u32 a) { int h = slot(a); if (s_tkey[h]) unknown(s_thunk[h]); h = slot(a | 1); if (s_tkey[h]) unknown(s_thunk[h]); }
/* the memory from a on got new contents */
void jit_changed(u32 a, u32 n) { int i, k = 0; a = (a & 0x1fffff) | 0x80000000u; for (i = 0; i < s_nf; i++) if (s_jfun[i].on && s_jfun[i].lo < a + n && s_jfun[i].hi > a) { s_jfun[i].on = 0; unbind(s_jfun[i].a); k++; } for (i = 0; i < HASH; i++) if (s_tkey[i] && s_tkey[i] - a < n && s_thunk[i][0] == 0xe1a0000bu) unknown(s_thunk[i]); if (k) hle_log("translator: %d functions replaced at %x\n", k, a); jit_report(0); }
/* for the log: how much was translated so far */
void jit_report(int all) { static int last; if (g_jitFuns >= last + 100 || (all && g_jitFuns != last)) { last = g_jitFuns; hle_log("translator: %d functions, %d instructions -> %d, %d KB of code used, %d ms\n", g_jitFuns, g_jitMips, g_jitWords, (int)((char *)s_p - (char *)s_buf) >> 10, g_jitUs / 1000); } }
/* FlushCache: the game has written code itself */
void jit_check(void) { int i, k = 0; for (i = 0; i < s_nf; i++) if (s_jfun[i].on && sum(s_jfun[i].lo, s_jfun[i].hi) != s_jfun[i].sum) { s_jfun[i].on = 0; unbind(s_jfun[i].a); k++; } if (k) hle_log("translator: %d functions were rewritten\n", k); }
__attribute__((naked)) static void enter_(C *c, u32 *t, u8 *ram) { __asm__("push {r4-r11, lr}\n sub sp, sp, #4\n mov r11, r0\n mov r10, r2\n blx r1\n add sp, sp, #4\n pop {r4-r11, pc}\n"); }
void jit_call(C *c, u32 a) { int k = a >> 2 & 1023; enter_(c, s_dyn[k].t && s_dyn[k].a == a ? s_dyn[k].t : jit_find(a), g_ram); }
static u32 s_sess; u32 jit_session(void) { return s_sess; }          /* a state fits only the run it was saved in: its stack holds addresses of code made then */
void jit_init(void) {
	int size; u32 *b = plat_code(&size); s_sess = (u32)plat_us() | 1; memset(s_tkey, 0, sizeof s_tkey); memset(s_dyn, 0, sizeof s_dyn); s_nf = 0; s_buf = b; s_end = b + size / 4; s_th = b + 64; s_thEnd = s_th + 4 * 12000; s_p = b;
	/* resolve: r12 = thunk + 8. push {r0, lr}; sub r0, r12, #8; ldr r12, =jit_bind; blx r12; mov r12, r0; pop {r0, lr}; bx r12 */
	s_resolve = s_p; e(0xe92d4001u); e(0xe24c0008u); e(0xe59fc00cu); e(0xe12fff3cu); e(0xe1a0c000u); e(0xe8bd4001u); e(0xe12fff1cu); e((u32)jit_bind);
	/* call by address: r0 = address. mov r1, r0, lsl #20; ldr r2, =s_dyn; add r1, r2, r1, lsr #19 (8 bytes for each of 1024); ldmia r1, {r2, r3}; cmp r2, r0; bxeq r3; else push {r0, lr}; ldr r12, =jit_find; blx r12; mov r12, r0; pop {r0, lr}; bx r12 */
	s_dynStub = s_p; e(0xe1a01a00u); e(0xe59f2024u); e(0xe08219a1u); e(0xe891000cu); e(0xe1520000u); e(0x012fff13u); e(0xe92d4001u); e(0xe59fc010u); e(0xe12fff3cu); e(0xe1a0c000u); e(0xe8bd4001u); e(0xe12fff1cu); s_p[-11] = 0xe59f2000u | ((char *)(s_p) - (char *)(s_p - 11) - 8); e((u32)s_dyn); *(s_p - 6) = 0xe59fc000u | ((char *)s_p - (char *)(s_p - 6) - 8); e((u32)jit_find);
	for (size = 0; size < 1024; size++) s_dyn[size].a = 1; s_p = s_thEnd; plat_imb(b, b + 64); }
