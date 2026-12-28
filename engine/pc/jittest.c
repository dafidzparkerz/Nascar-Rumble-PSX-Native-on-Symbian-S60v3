/* The translator (engine/src/jit.c) against a plain interpreter: random functions, run in the ARM emulator. tools/jittest.sh */
#include "game.h"
#include "../src/rec.h"
#include "../src/jit.h"
#include "../src/plat_api.h"
u8 g_ram[0x200000 + 4096] __attribute__((aligned(4096))); static u8 s_copy[0x200000]; GteRegs g_gte; int mips_hi, mips_lo; int t_opt(int k); void *memcpy(void *, const void *, __SIZE_TYPE__); int g_noDraw = 1; int cdda_room(void) { return 32700; } void snd_render(short *b, int n) { } void gt_show(void *dst, int pitch, int bits, int W, int H, const unsigned short *px, int w, int h, int stride) { }
static void out(const char *s) { plat_log(s); } static void hexs(char *o, u32 v) { int i; for (i = 0; i < 8; i++) o[i] = "0123456789abcdef"[v >> (28 - 4 * i) & 15]; o[8] = 0; }
void hle_log(const char *f, ...) { if (f[12] != ' ') return; out(f); } static void say(const char *a, u32 v) { char b[200], *p = b; while (*a) *p++ = *a++; hexs(p, v); p += 8; *p++ = '\n'; *p = 0; out(b); }
static int s_brk, s_bad; void BRK(u32 a) { s_brk++; } void jit_none(C *c) { s_bad = 1; say("none, ra ", c->r[31]); } void jit_full(void) { out("full\n"); p_exit(3); } int jit_isCode(u32 a) { return a >= 0x80010000u; }
void (*jit_gte(u32 op))(void) { return 0; } void jit_gteAny(u32 op) { s_brk += 100; }
static u32 s_seed; static u32 rnd(u32 n) { s_seed = s_seed * 1664525 + 1013904223; return (s_seed >> 8) % n; }
/* the function that is called: v0, v1 and the temporary registers are changed */
static void callee(C *c) { int i; c->r[2] = c->r[4] * 7 + c->r[16] + c->r[31]; c->r[3] = c->r[5] ^ c->r[17]; for (i = 1; i < 26; i++) if (i == 1 || (i > 3 && i < 16) || i > 23) c->r[i] = 0xdead0000u + i; c->hi = c->lo = 5; S32(0x80100000u + (c->r[2] & 0xffc), c->r[29] + c->r[18]); }
#define CALLEE 0x80040000u
JitFn jit_hook(u32 a) { return a == CALLEE ? callee : 0; }
static int s_steps; static void interp(C *c, u32 pc) {
	u32 ra0 = c->r[31], nx = pc + 4; s_steps = 0; for (;;) { u32 w = L32(pc), t = nx + 4, S = c->r[w >> 21 & 31], T = c->r[w >> 16 & 31], A = S + (s32)(short)w, u = w & 0xffff, bt = pc + 4 + (short)w * 4; int o = w >> 26, f = w & 63, d = w >> 11 & 31, rt = w >> 16 & 31, h = w >> 6 & 31, i = (short)w; if (pc == CALLEE) { callee(c); pc = c->r[31]; nx = pc + 4; continue; } if (s_steps++ > 2500) { s_bad = 2; return; }
#define D(v) { u32 v_ = v; if (d) c->r[d] = v_; }
#define TT(v) { u32 v_ = v; if (rt) c->r[rt] = v_; }
		switch (o) {
		case 0: switch (f) { case 0: D(T << h) break; case 2: D(T >> h) break; case 3: D((s32)T >> h) break; case 4: D(T << (S & 31)) break; case 6: D(T >> (S & 31)) break; case 7: D((s32)T >> (S & 31)) break;
			case 8: t = S; break; case 9: t = S; D(pc + 8) break; case 16: D(c->hi) break; case 18: D(c->lo) break; case 17: c->hi = S; break; case 19: c->lo = S; break; case 24: MULT(S, T) break; case 25: MULTU(S, T) break; case 26: DIV(S, T); break; case 27: DIVU(S, T); break;
			case 33: D(S + T) break; case 35: D(S - T) break; case 36: D(S & T) break; case 37: D(S | T) break; case 38: D(S ^ T) break; case 39: D(~(S | T)) break; case 42: D((s32)S < (s32)T) break; case 43: D(S < T) break; } break;
		case 1: { int q = rt & 1 ? (s32)S >= 0 : (s32)S < 0; if (rt & 16) c->r[31] = pc + 8; if (q) t = bt; break; }
		case 2: t = (pc & 0xf0000000u) | (w & 0x3ffffff) << 2; break; case 3: c->r[31] = pc + 8; t = (pc & 0xf0000000u) | (w & 0x3ffffff) << 2; break; case 4: if (S == T) t = bt; break; case 5: if (S != T) t = bt; break; case 6: if ((s32)S <= 0) t = bt; break; case 7: if ((s32)S > 0) t = bt; break;
		case 9: TT(A) break; case 10: TT((s32)S < i) break; case 11: TT(S < (u32)i) break; case 12: TT(S & u) break; case 13: TT(S | u) break; case 14: TT(S ^ u) break; case 15: TT(u << 16) break;
		case 32: TT(L8S(A)) break; case 33: TT(L16S(A)) break; case 35: TT(L32(A)) break; case 36: TT(L8(A)) break; case 37: TT(L16(A)) break; case 34: TT(LWL(A, T)) break; case 38: TT(LWR(A, T)) break; case 40: S8(A, T); break; case 41: S16(A, T); break; case 43: S32(A, T); break; case 42: SWL(A, T); break; case 46: SWR(A, T); break;
		case 50: if (rt == 1) GTE_D1(L32(A)); else if (rt == 15) GTE_D15(L32(A)); else if (rt == 9) GTE_D9(L32(A)); else if (rt == 28) GTE_D28(L32(A)); else GD(rt) = L32(A); break; case 58: S32(A, rt == 31 ? GTE_RD31() : rt == 28 ? GTE_RD28() : GD(rt)); break;
		case 18: switch (w >> 21 & 31) { case 0: TT(d == 31 ? GTE_RD31() : d == 28 ? GTE_RD28() : d == 15 ? GD(14) : GD(d)) break; case 4: if (d == 1) GTE_D1(T); else if (d == 15) GTE_D15(T); else if (d == 9) GTE_D9(T); else if (d == 28) GTE_D28(T); else GD(d) = T; break; case 2: TT(GTE_RC(d)) break; case 6: GTE_C(d, T); break; } break; }
		pc = nx; nx = t; if (pc == 0x80001000u) return; } }
/* ---- a random function ---- */
static u32 s_p; static void w_(u32 x) { S32(s_p, x); s_p += 4; }
static const u8 RG[] = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 16, 17, 18, 19, 20, 0, 31, 1, 30 }; static int s_nr, s_nots;
static int r_(void) { return RG[rnd(s_nr)]; } static int wr_(void) { int r; do r = r_(); while (r == 31 && 1); return r; }
#define RI(o, s, t, i) ((u32)(o) << 26 | (s) << 21 | (t) << 16 | ((i) & 0xffff))
#define RR(f, s, t, d, h) ((s) << 21 | (t) << 16 | (d) << 11 | (h) << 6 | (f))
/* one harmless instruction. s6, s7: addresses of data */
static u32 any(void) {
	static const u8 F3[] = { 33, 35, 36, 37, 38, 39, 42, 43, 33, 33, 35 }, FS[] = { 0, 2, 3 }, FV[] = { 4, 6, 7 }, IM[] = { 9, 9, 9, 10, 11, 12, 13, 14, 15 }, LD[] = { 32, 33, 35, 36, 37, 35, 35 }, ST[] = { 40, 41, 43, 43 }, GR[] = { 0, 1, 9, 12, 13, 15, 24, 28, 30, 31, 14, 2 }; int b = rnd(3) ? 22 : 23, k = rnd(100); static const int SM[] = { 0, 1, -1, 4, -4, 255, 256, 4095, 0x7fff, -0x8000, 0x1234, 0xff, 0xff00 }; int im = rnd(2) ? SM[rnd(13)] : (int)rnd(0x10000);
	if (k < 28) return RR(F3[rnd(11)], r_(), r_(), wr_(), 0); if (k < 38) return RR(FS[rnd(3)], 0, r_(), wr_(), rnd(32)); if (k < 41) return RR(FV[rnd(3)], r_(), r_(), wr_(), 0); if (k < 64) { int o = IM[rnd(9)]; return RI(o, o == 15 ? 0 : r_(), wr_(), im); }
	if (k < 80) { int o = LD[rnd(7)], m = o == 35 ? ~3 : o == 33 || o == 37 ? ~1 : ~0; return RI(o, b, wr_(), ((int)rnd(0x9000) - 0x4800) & m); } if (k < 90) { int o = ST[rnd(4)], m = o == 43 ? ~3 : o == 41 ? ~1 : ~0; return RI(o, b, r_(), ((int)rnd(0x9000) - 0x4800) & m); }
	if (k < 92) { static const u8 U[] = { 34, 38, 42, 46 }; if (!s_nots) return RI(U[rnd(4)], b, wr_(), rnd(999)); } if (k < 95) { static const u8 M[] = { 24, 25, 26, 27 }; return RR(M[rnd(s_nots ? 2 : 4)], r_(), r_(), 0, 0); } if (k < 97) return RR(rnd(2) ? 16 : 18, 0, 0, wr_(), 0);
	if (k < 98) return RI(50, b, GR[rnd(s_nots ? 5 : 12)], rnd(999) & ~3); k = rnd(4); { int g = GR[rnd(s_nots ? 3 : 12)]; return 18u << 26 | (k == 0 ? 0 : k == 1 ? 4 : k == 2 ? 2 : 6) << 21 | (k & 1 ? r_() : wr_()) << 16 | (k == 1 && g == 31 ? 30 : g) << 11; } }
static void body(int n, int depth) {
	while (n-- > 0) { int k = rnd(100), i; if (k < 70 || depth > 3) { w_(any()); continue; }
		if (k < 80) { u32 at; int o = 4 + rnd(4), s = r_(), t = o < 6 ? r_() : 0; if (rnd(3) == 0) { int q = wr_(); w_(rnd(2) ? RR(rnd(2) ? 42 : 43, r_(), r_(), q, 0) : RI(rnd(2) ? 10 : 11, r_(), q, rnd(0x10000))); if (q) { s = q; t = 0; o = 4 + rnd(2); } } at = s_p; w_(0); w_(any()); body(rnd(6), depth + 1); S32(at, rnd(6) ? RI(o, s, t, (s_p - at - 4) >> 2) : RI(1, s, rnd(2), (s_p - at - 4) >> 2)); continue; }    /* if */
		if (k < 87) { u32 at; int cr = 11 + depth; w_(RI(9, 0, cr, 1 + rnd(4))); at = s_p; body(1 + rnd(6), depth + 1); w_(RI(9, cr, cr, -1)); w_(RI(rnd(2) ? 5 : 7, cr, 0, (int)(at - s_p - 4) >> 2)); w_(any()); continue; }      /* loop */
		if (k < 91) { u32 a, b; int s = r_(); a = s_p; w_(0); w_(any()); body(rnd(4), depth + 1); b = s_p; w_(0); w_(any()); S32(a, RI(5, s, 0, (s_p - a - 4) >> 2)); body(rnd(4), depth + 1); S32(b, 2u << 26 | (s_p & 0xfffffff) >> 2); continue; }    /* if else */
		if (!s_nots && k < 97) { int late = rnd(3); w_(late ? 3u << 26 | (CALLEE & 0xfffffff) >> 2 : RI(15, 0, 25, CALLEE >> 16)); if (!late) w_(RR(9, 25, 0, 31, 0)); w_(any()); for (i = 0; i < 26; i++) if (i == 1 || (i > 3 && i < 16) || i > 23) w_(RI(9, 16 + (i & 3), i, i * 77)); s_p = s_p; if (depth) for (i = 0; i < 4; i++) w_(RI(9, 0, 11 + i, 1)); if (rnd(2)) w_(RR(24, 2, 3, 0, 0)); else { w_(RR(17, 2, 0, 0, 0)); w_(RR(19, 3, 0, 0, 0)); } continue; }
		{ int m = 2 + rnd(5), q = wr_(); u32 tb, lb[8], en[8], j; if (!q || q == 9 || q == 10) q = 2; w_(RI(12, r_(), 9, 7)); w_(RI(11, 9, 10, m)); lb[7] = s_p; w_(0); w_(RR(0, 0, 9, 9, 2)); tb = 0x80060000u + rnd(0x800) * 32; w_(RI(15, 0, 10, (tb + 0x8000) >> 16)); w_(RR(33, 10, 9, 10, 0)); w_(RI(35, 10, 10, (short)tb)); w_(0); w_(RR(8, 10, 0, 0, 0)); w_(any());
			for (i = 0; i < m; i++) { S32(tb + 4 * i, s_p); body(rnd(3), depth + 1); en[i] = s_p; w_(0); w_(any()); } j = s_p; for (i = 0; i < m; i++) S32(en[i], 2u << 26 | (j & 0xfffffff) >> 2); S32(lb[7], RI(4, 10, 0, (j - lb[7] - 4) >> 2)); } } }            /* switch */
static int same(C *a, C *b, u32 regs) { int i, r = 1; for (i = 1; i < 32; i++) if (regs >> i & 1 && a->r[i] != b->r[i]) r = 0; return r; }
void t_main(void) {
	int n, seed0 = t_opt(0), i, fails = 0, cnt = t_opt(1); static GteRegs g0, g1; jit_init(); S32(CALLEE, 0);
	for (n = seed0; n < seed0 + cnt; n++) { C a, b, z; u32 st = 0x80020000u, k; int words; s_seed = n * 7919 + 1; s_bad = 0; s_nots = rnd(3) == 0; s_nr = 4 + rnd(15); if (s_nr > 18) s_nr = 18; s_brk = 0;
		for (i = 0; i < 0x3000; i++) ((u32 *)(g_ram + 0x100000 - 0x6000))[i] = rnd(3) ? rnd(0x7fffff) * 517 : rnd(256); s_p = st; if (!s_nots) { w_(RI(9, 29, 29, -48)); w_(RI(43, 29, 31, 40)); for (i = 0; i < 8; i++) w_(RI(43, 29, 16 + i, 8 + 4 * i)); }
		else for (i = 0; i < 1; i++) ; body(3 + rnd(rnd(4) ? 14 : 60), 0); if (!s_nots) { w_(RI(35, 29, 31, 40)); if (rnd(2)) for (i = 0; i < 8; i++) w_(RI(35, 29, 16 + i, 8 + 4 * i)); w_(RI(9, 29, 29, 48)); } w_(0x03e00008); w_(0); words = (s_p - st) >> 2;
		if (rnd(2)) S32(s_p - 4, any() & 0xfc00f800u | 0);  if (L32(s_p - 4) >> 26 >= 16 || L32(s_p - 4) >> 26 == 0) S32(s_p - 4, 0); if (n % 200 == 199) jit_init(); jit_changed(st, 0x10000);
		for (i = 0; i < 32; i++) z.r[i] = rnd(4) ? rnd(0x7fffff) * 517 : rnd(3) - 1; z.r[0] = 0; z.r[22] = 0x80100000u; z.r[23] = 0x80101000u; z.r[29] = 0x801ff000u; z.r[31] = 0x80001000u; z.hi = 3; z.lo = 4; for (i = 0; i < 64; i++) ((u32 *)&g0)[i] = (short)rnd(65536); g0.d[31] = 0;
		g_gte = g0; memcpy(s_copy + 0xf8000, g_ram + 0xf8000, 0x10000); a = b = z; interp(&a, st); if (s_bad) { s_bad = 0; continue; } g1 = g_gte; for (i = 0xf8000; i < 0x108000; i += 4) { u32 t = *(u32 *)(g_ram + i); *(u32 *)(g_ram + i) = *(u32 *)(s_copy + i); *(u32 *)(s_copy + i) = t; } g_gte = g0; jit_call(&b, st);
		{ u32 regs = JIT_ABI ? 0xf0ff000cu : ~1u; int bad = !same(&a, &b, regs) || a.lo != b.lo || a.hi != b.hi || s_bad; for (i = 0xf8000; i < 0x108000 && !bad; i += 4) if (*(u32 *)(g_ram + i) != *(u32 *)(s_copy + i)) { bad = 2; k = i; } for (i = 0; i < 31 && !bad; i++) if (g1.d[i] != g_gte.d[i]) { bad = 3; k = i; }
			if (bad && fails++ < 4) { say("DIFFERENT seed ", n); say(" words ", words); if (bad > 1) say(bad == 2 ? " memory " : " geometry register ", k); for (i = 1; i < 32; i++) if (regs >> i & 1 && a.r[i] != b.r[i]) { say(" register ", i); say("   right ", a.r[i]); say("   made  ", b.r[i]); } if (a.lo != b.lo || a.hi != b.hi) out(" hi lo\n"); if (words < 60) for (i = 0; i < words; i++) say("    ", L32(st + 4 * i)); } } }
	say("functions tried ", cnt); say("wrong ", fails); say("translated again ", g_jitAgain); p_exit(fails); }
