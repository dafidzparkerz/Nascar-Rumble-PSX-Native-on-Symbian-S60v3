/* The geometry coprocessor's commands. Registers as in gte.h: 16 bit ones are kept extended to 32 bit. */
#include "rec.h"
#include "game.h"
#include "state.h"
typedef C Cpu;
typedef long long s64; typedef unsigned u32; typedef unsigned char u8;
GteRegs g_gte; int mips_hi, mips_lo;
#define D g_gte.d
#define C g_gte.c
#define FE 0x80000000u
#if defined(__arm__)
GI s64 row(u32 m, u32 xy, int c, int z) { s64 a = (s64)c * z; int lo = (int)a, hi = (int)(a >> 32); __asm__("smlald %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(m), "r"(xy)); return ((s64)hi << 32) | (u32)lo; }
#else
GI s64 row(u32 m, u32 xy, int c, int z) { return (s64)((short)m * (short)xy) + (s64)((short)(m >> 16) * (short)(xy >> 16)) + (s64)c * z; }
#endif
static u8 s_divt[258];
void gte_start(void) { int i; for (i = 0; i < 257; i++) { int q = (0x40000 / (i + 0x100) + 1) / 2 - 0x101; s_divt[i] = q < 0 ? 0 : q; } }
GI u32 divi(u32 n, u32 d) { int sh, r1, r2, r3; u32 q; if (n >= d * 2) return 0x1ffff;
	sh = __builtin_clz(d) - 16; r1 = (d << sh) & 0x7fff; r2 = s_divt[(r1 + 0x40) >> 7] + 0x101; r3 = ((0x80 - (r2 * (r1 + 0x8000))) >> 8) & 0x1ffff;
	q = (u32)((((unsigned long long)(u32)(((u32)(r2 * r3) + 0x80) >> 8) * (n << sh)) + 0x8000) >> 16); return q > 0x1ffff ? 0x1ffff : q; }
GI void push(u32 *f, int z) { if (z & ~0xffff) { z = z < 0 ? 0 : 0xffff; *f |= FE | 1 << 18; } D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = z; }
GI int lim(u32 *f, int v, int lo, int hi, u32 bit) { if (v < lo) { *f |= bit; return lo; } if (v > hi) { *f |= bit; return hi; } return v; }
GI u32 persp(u32 xy, int z, u32 *flag) { u32 f = *flag, h, hh; int m1, m2, m3, sz, sx, sy, t, hi; s64 px, py;
	m1 = (int)C[5] + (int)(row(C[0], xy, (short)C[1], z) >> 12); m2 = (int)C[6] + (int)(row(C[1] >> 16 | C[2] << 16, xy, (int)C[2] >> 16, z) >> 12); m3 = (int)C[7] + (int)(row(C[3], xy, (short)C[4], z) >> 12);
	D[25] = m1; D[26] = m2; D[27] = m3;
	if (m1 != (short)m1) { m1 = m1 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 24; }
	if (m2 != (short)m2) { m2 = m2 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 23; }
	sz = m3; if (sz & ~0xffff) { sz = sz < 0 ? 0 : 0xffff; f |= FE | 1 << 18; }
	if (m3 != (short)m3) { m3 = m3 < 0 ? -0x8000 : 0x7fff; f |= 1 << 22; }
	D[9] = m1; D[10] = m2; D[11] = m3; D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = sz;
	hh = C[26] & 0xffff; if (hh >= (u32)sz * 2) { f |= FE | 1 << 17; h = 0x1ffff; } else h = divi(hh, sz);
	px = (s64)(int)C[24] + (s64)m1 * (int)h; py = (s64)(int)C[25] + (s64)m2 * (int)h;
	if (px != (int)px) f |= px > 0 ? FE | 1 << 16 : FE | 1 << 15;
	if (py != (int)py) f |= py > 0 ? FE | 1 << 16 : FE | 1 << 15;
	hi = (int)(px >> 32); t = (int)(px >> 16); if (hi > 32767) t = 0x7fffffff; if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 14; } sx = t;
	hi = (int)(py >> 32); t = (int)(py >> 16); if (hi > 32767) t = 0x7fffffff; if (t > 0x3ff || t < -0x400) { t = t < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 13; } sy = t;
	D[12] = D[13]; D[13] = D[14]; D[14] = (sx & 0xffff) | (u32)sy << 16; *flag = f; return h; }
GI void depthq(u32 h, u32 f) { s64 a = (s64)(int)C[28] + (s64)(short)C[27] * (int)h; int v; if (a != (int)a) f |= a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a;
	v = (int)(a >> 12); if (v < 0 || v > 0x1000) { f |= 1 << 12; v = v < 0 ? 0 : 0x1000; } D[8] = v; C[31] = f; }
#define NOI __attribute__((noinline))
static NOI void rtpsLong(void) { u32 f = 0, h = persp(D[0], (short)D[1], &f); depthq(h, f); }
static NOI void rtptLong(void) { u32 f = 0, h; persp(D[0], (short)D[1], &f); persp(D[2], (short)D[3], &f); h = persp(D[4], (short)D[5], &f); depthq(h, f); }
/* The same for a point with nothing out of range (no flag to set): about a third of the work. Anything unusual: nothing is written yet, and the long way does it all again */
#if defined(__arm__)
GI int row12(int t, u32 m, u32 xy, int c, int z) { int lo, hi; __asm__("smull %0, %1, %2, %3" : "=&r"(lo), "=&r"(hi) : "r"(c), "r"(z)); __asm__("smlald %0, %1, %2, %3" : "+r"(lo), "+r"(hi) : "r"(m), "r"(xy)); t += (u32)lo >> 12; return t + (int)((u32)hi << 20); }
GI int smlaw(int a, int b, int s) { int r; __asm__("smlawb %0, %1, %2, %3" : "=r"(r) : "r"(b), "r"(s), "r"(a)); return r; }
#else
GI int row12(int t, u32 m, u32 xy, int c, int z) { return t + (int)(row(m, xy, c, z) >> 12); }
GI int smlaw(int a, int b, int s) { return a + (int)((s64)b * (short)s >> 16); }
#endif
typedef struct { int m1, m2, m3; u32 xy, h; } Pt;
#define CAM u32 a0 = C[0], a2 = C[2], ma = C[1] >> 16 | a2 << 16, a3 = C[3], hh = C[26] & 0xffff; int c1 = (short)C[1], c2 = (int)a2 >> 16, c4 = (short)C[4], ox = C[24], oy = C[25]; if ((ox | oy) & 0xffff) goto slow; ox >>= 16; oy >>= 16;
#define POINT(o, vxy, vz) { u32 xy = vxy, d, r1, r2, r3, n; int z = (short)(vz), sh, sx, sy; o.m1 = row12(C[5], a0, xy, c1, z); o.m2 = row12(C[6], ma, xy, c2, z); o.m3 = row12(C[7], a3, xy, c4, z); \
	if ((((u32)o.m1 + 0x8000) | ((u32)o.m2 + 0x8000) | (u32)o.m3 << 1) >> 16 || o.m3 < 0) goto slow; d = o.m3; if (hh >= d * 2) goto slow; \
	sh = __builtin_clz(d) - 16; r1 = d << sh; r2 = s_divt[(r1 - 0x8000 + 0x40) >> 7] + 0x101; r3 = ((0x80 - r2 * r1) >> 8) & 0x1ffff; n = (r2 * r3 + 0x80) >> 8; \
	{ unsigned long long w_ = (unsigned long long)n * (hh << sh) + 0x8000; o.h = (u32)(w_ >> 16); } if (o.h > 0x1ffff) o.h = 0x1ffff; \
	sx = smlaw(ox, o.h, o.m1); sy = smlaw(oy, o.h, o.m2); if (((u32)(sx + 0x400) | (u32)(sy + 0x400)) >> 11) goto slow; o.xy = (sx & 0xffff) | (u32)sy << 16; }
GI void ptEnd(const Pt *o) { int v; s64 a = (s64)(int)C[28] + (s64)(short)C[27] * (int)o->h; u32 f = 0; D[25] = D[9] = o->m1; D[26] = D[10] = o->m2; D[27] = D[11] = o->m3; if (a != (int)a) f = a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a;
	v = (int)(a >> 12); if ((u32)v > 0x1000) { f |= 1 << 12; v = v < 0 ? 0 : 0x1000; } D[8] = v; C[31] = f; }
void gte_0x0180001(void) { Pt o; CAM POINT(o, D[0], D[1]) D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = o.m3; D[12] = D[13]; D[13] = D[14]; D[14] = o.xy; ptEnd(&o); return;
slow: rtpsLong(); }
/* Three points. First all are turned (rot3: nine rows, the matrix stays in the registers), then each is brought to the picture. Near the camera and beside the picture many have something
   out of range (four of ten in a rally): that is put right on the spot, not by doing all of it again */
#define ODD(x) __builtin_expect(!!(x), 0)
#define SAT(v) ((v) != (short)(v) ? (v) < 0 ? -0x8000 : 0x7fff : (v))
#if defined(__arm__)
unsigned long long rtpt3(const u32 *d, const u32 *c, int *o, const u8 *tab);          /* o: nine rows, then for each point z, the place in the picture and one word free. Gives the flags and, above them, the last h / z */
#define ROWS(m, mul, c, t) " " mul " r1, lr, " c "\n mov r2, r1, asr #31\n smlald r1, r2, " m ", r12\n add r1, " t ", r1, lsr #12\n add r1, r1, r2, lsl #20\n str r1, [r5], #4\n"
#define ROT1(k) " ldr r12, [r0, #" #k "]\n ldrsh lr, [r0, #" #k "+4]\n" ROWS("r4", "smulbb", "r3", "r9") ROWS("r6", "smulbt", "r3", "r10") ROWS("r8", "smulbb", "r7", "r11")
#define SETNE(b) " orrne r8, r8, #0x80000000\n orrne r8, r8, #" #b "\n"
__asm__(".text\n.arm\n.align 5\n.global rtpt3\n.type rtpt3,%function\nrtpt3:\n stmfd sp!, {r1-r11, lr}\n mov r12, r1\n ldmia r12!, {r4, r5, r6, r8}\n ldmia r12, {r7, r9, r10, r11}\n"
" pkhbt r3, r5, r6\n mov r5, r5, lsr #16\n orr r6, r5, r6, lsl #16\n mov r5, r2\n" ROT1(0) ROT1(8) ROT1(16)
/* r3 r4 the middle of the picture, r5 h << 8, r6 table, r8 flags, r9 0x101, lr end */
" ldmia sp, {r1, r2, r6}\n mov r0, r2\n add lr, r2, #36\n add r1, r1, #96\n ldmia r1, {r3, r4, r5}\n mov r3, r3, asr #16\n mov r4, r4, asr #16\n mov r5, r5, lsl #16\n mov r5, r5, lsr #8\n mov r8, #0\n mov r9, #0x100\n orr r9, r9, #1\n sub r6, r6, #0x100\n"
"1: ldmia r0!, {r10, r11, r12}\n add r1, r10, #0x8000\n add r2, r11, #0x8000\n orr r1, r1, r2\n orr r1, r1, r12\n orr r1, r1, r12, lsl #1\n cmp r1, #0x10000\n bcs 5f\n"
"2: cmp r5, r12, lsl #9\n str r12, [r0, #24]\n bcs 6f\n clz r1, r12\n sub r1, r1, #16\n mov r2, r12, lsl r1\n add r7, r2, #0x40\n ldrb r7, [r6, r7, lsr #7]\n mov r1, r5, lsl r1\n add r7, r7, r9\n mul r2, r7, r2\n rsb r2, r2, #0x80\n mov r2, r2, lsl #7\n mov r2, r2, lsr #15\n"
" mul r2, r7, r2\n add r2, r2, #0x80\n bic r2, r2, #0xff\n smmulr r1, r2, r1\n usat r1, #17, r1\n"
"3: smlawb r2, r1, r10, r3\n smlawb r7, r1, r11, r4\n add r10, r2, #0x400\n add r11, r7, #0x400\n orr r10, r10, r11\n cmp r10, #0x800\n bcs 7f\n"
"4: pkhbt r2, r2, r7, lsl #16\n cmp r0, lr\n str r2, [r0, #28]\n bne 1b\n mov r0, r8\n add sp, sp, #12\n ldmfd sp!, {r4-r11, pc}\n"
"5: ssat r1, #16, r10\n cmp r1, r10\n mov r10, r1\n orrne r8, r8, #0x81000000\n ssat r1, #16, r11\n cmp r1, r11\n mov r11, r1\n" SETNE(0x800000) " ssat r1, #16, r12\n cmp r1, r12\n orrne r8, r8, #0x400000\n usat r1, #16, r12\n cmp r1, r12\n mov r12, r1\n" SETNE(0x40000) " b 2b\n"
"6: orr r8, r8, #0x80000000\n orr r8, r8, #0x20000\n mvn r1, #0\n mov r1, r1, lsr #15\n b 3b\n"
"7: ssat r12, #16, r2\n cmp r2, r12\n orrne r8, r8, #0x80000000\n orrgt r8, r8, #0x10000\n orrlt r8, r8, #0x8000\n ssat r12, #16, r7\n cmp r7, r12\n orrne r8, r8, #0x80000000\n orrgt r8, r8, #0x10000\n orrlt r8, r8, #0x8000\n"
" ssat r12, #11, r2\n cmp r12, r2\n mov r2, r12\n" SETNE(0x4000) " ssat r12, #11, r7\n cmp r12, r7\n mov r7, r12\n" SETNE(0x2000) " b 4b\n");
void gte_0x0280030(void) { int m[18]; unsigned long long q; u32 *d = D; const u32 *c = C; if (ODD((c[24] | c[25]) & 0xffff)) { rtptLong(); return; } q = rtpt3(d, c, m, s_divt);
	d[16] = d[19]; d[17] = m[9]; d[18] = m[12]; d[19] = m[15]; d[12] = m[10]; d[13] = m[13]; d[14] = m[16];
	d[25] = m[6]; d[26] = m[7]; d[27] = m[8]; d[9] = SAT(m[6]); d[10] = SAT(m[7]); d[11] = SAT(m[8]); depthq((u32)(q >> 32), (u32)q); }
#else
static void rot3(const u32 *d, const u32 *c, int *o) { int k; for (k = 0; k < 3; k++, d += 2, o += 3) { o[0] = row12(c[5], c[0], d[0], (short)c[1], (short)d[1]); o[1] = row12(c[6], c[1] >> 16 | c[2] << 16, d[0], (int)c[2] >> 16, (short)d[1]); o[2] = row12(c[7], c[3], d[0], (short)c[4], (short)d[1]); } }
void gte_0x0280030(void) { int m[9], *o = m, ox, oy, i; u32 f = 0, hh, h = 0, z[3], xy[3]; const u8 *tab = s_divt; { u32 a = C[24], b = C[25]; if (ODD((a | b) & 0xffff)) { rtptLong(); return; } ox = (int)a >> 16; oy = (int)b >> 16; }
	rot3(D, C, m); hh = C[26] & 0xffff;
	for (i = 0; i < 3; i++, o += 3) { int i1 = o[0], i2 = o[1], sx, sy; u32 d = o[2];
		if (ODD((((u32)i1 + 0x8000) | ((u32)i2 + 0x8000) | d << 1) >> 16 || (int)d < 0)) { int m3 = d; if (i1 != (short)i1) { i1 = i1 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 24; } if (i2 != (short)i2) { i2 = i2 < 0 ? -0x8000 : 0x7fff; f |= FE | 1 << 23; }
			if (d & ~0xffff) { f |= FE | 1 << 18; d = (int)d < 0 ? 0 : 0xffff; } if (m3 != (short)m3) f |= 1 << 22; }
		z[i] = d; if (ODD(hh >= d * 2)) { f |= FE | 1 << 17; h = 0x1ffff; } else { u32 sh = __builtin_clz(d) - 16, r1 = d << sh, r2 = tab[(r1 - 0x8000 + 0x40) >> 7] + 0x101, r3 = (0x80 - r2 * r1) << 7 >> 15, n = (r2 * r3 + 0x80) >> 8;
			unsigned long long w = (unsigned long long)n * (hh << sh) + 0x8000; h = (u32)(w >> 16); if (h > 0x1ffff) h = 0x1ffff; }
		sx = smlaw(ox, h, i1); sy = smlaw(oy, h, i2); if (ODD(((u32)(sx + 0x400) | (u32)(sy + 0x400)) >> 11)) {
			if (sx != (short)sx) f |= sx > 0 ? FE | 1 << 16 : FE | 1 << 15; if (sy != (short)sy) f |= sy > 0 ? FE | 1 << 16 : FE | 1 << 15;
			if (sx > 0x3ff || sx < -0x400) { sx = sx < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 14; } if (sy > 0x3ff || sy < -0x400) { sy = sy < 0 ? -0x400 : 0x3ff; f |= FE | 1 << 13; } }
		xy[i] = (sx & 0xffff) | (u32)sy << 16; }
	D[16] = D[19]; D[17] = z[0]; D[18] = z[1]; D[19] = z[2]; D[12] = xy[0]; D[13] = xy[1]; D[14] = xy[2];
	D[25] = m[6]; D[26] = m[7]; D[27] = m[8]; D[9] = SAT(m[6]); D[10] = SAT(m[7]); D[11] = SAT(m[8]); depthq(h, f); }
#endif
#ifdef GTETEST
void rtptOld(void) { rtptLong(); }
#endif
void gte_0x0400006(void) { gte_0x1400006(); }
void gte_0x1400006(void) { int x0 = (short)D[12], y0 = (int)D[12] >> 16, x1 = (short)D[13], y1 = (int)D[13] >> 16, x2 = (short)D[14], y2 = (int)D[14] >> 16; s64 a = (s64)x0 * (y1 - y2) + (s64)x1 * (y2 - y0) + (s64)x2 * (y0 - y1);
	C[31] = a == (int)a ? 0 : a > 0 ? FE | 1 << 16 : FE | 1 << 15; D[24] = (u32)a; }
/* results of three rows into MAC and IR */
GI void irs(u32 *f, int m1, int m2, int m3, int lm) { int lo = lm ? 0 : -0x8000; D[25] = m1; D[26] = m2; D[27] = m3;
	D[9] = lim(f, m1, lo, 0x7fff, FE | 1 << 24); D[10] = lim(f, m2, lo, 0x7fff, FE | 1 << 23); D[11] = lim(f, m3, lo, 0x7fff, 1 << 22); }
GI u32 ovf(s64 a, int k) { return a > 0x7ffffffffffLL ? FE | 1 << (30 - k) : a < -0x80000000000LL ? FE | 1 << (27 - k) : 0; }
GI void mvmva(int sf, int mx, int v, int cv, int lm) { const u32 *m = C + mx * 8; u32 xy, f = 0; int z, sh = sf * 12; s64 a, b, c;
	if (v == 3) { xy = (D[9] & 0xffff) | D[10] << 16; z = (short)D[11]; } else { xy = D[v * 2]; z = (short)D[v * 2 + 1]; }
	a = row(m[0], xy, (short)m[1], z); b = row(m[1] >> 16 | m[2] << 16, xy, (int)m[2] >> 16, z); c = row(m[3], xy, (short)m[4], z);
	if (cv != 3) { const u32 *t = C + 5 + cv * 8; a += (s64)(int)t[0] << 12; b += (s64)(int)t[1] << 12; c += (s64)(int)t[2] << 12; f = ovf(a, 0) | ovf(b, 1) | ovf(c, 2); }
	irs(&f, (int)(a >> sh), (int)(b >> sh), (int)(c >> sh), lm); C[31] = f; }
#define MV(op) void gte_##op(void) { mvmva(op >> 19 & 1, op >> 17 & 3, op >> 15 & 3, op >> 13 & 3, op >> 10 & 1); }
MV(0x0480012) MV(0x0486012) MV(0x0498012) MV(0x049e012) MV(0x041e012) MV(0x04a6412) MV(0x04da412) MV(0x048e012) MV(0x0496012) MV(0x04a6012)
GTE_EXTRA(MV)
/* MAC to the colour FIFO */
GI void rgb(u32 *f) { u32 r = lim(f, (int)D[25] >> 4, 0, 255, 1 << 21), g = lim(f, (int)D[26] >> 4, 0, 255, 1 << 20), b = lim(f, (int)D[27] >> 4, 0, 255, 1 << 19); D[20] = D[21]; D[21] = D[22]; D[22] = r | g << 8 | b << 16 | (D[6] & 0xff000000u); }
GI void dpc(u32 *f, u32 c) { int i0 = D[8], m[3], k; for (k = 0; k < 3; k++) { int v = (int)(c >> 8 * k & 255) << 16; int t = lim(f, (int)((((s64)(int)C[21 + k] << 12) - v) >> 12), -0x8000, 0x7fff, k == 0 ? FE | 1 << 24 : k == 1 ? FE | 1 << 23 : 1 << 22); m[k] = (int)((v + (s64)t * i0) >> 12); }
	irs(f, m[0], m[1], m[2], 0); rgb(f); }
void gte_0x0780010(void) { u32 f = 0; dpc(&f, D[6]); C[31] = f; }
/* the colour times light, plain or with the fog; m: the three results before the shift */
GI void ccol(u32 *f) { u32 c = D[6]; irs(f, (int)((c & 255) * D[9]) >> 8, (int)((c >> 8 & 255) * D[10]) >> 8, (int)((c >> 16 & 255) * D[11]) >> 8, 1); rgb(f); }
GI void fog(u32 *f, const int *v, int lm) { int i0 = D[8], m[3], k; for (k = 0; k < 3; k++) { int t = lim(f, (int)((((s64)(int)C[21 + k] << 12) - v[k]) >> 12), -0x8000, 0x7fff, k == 0 ? FE | 1 << 24 : k == 1 ? FE | 1 << 23 : 1 << 22); m[k] = (int)((v[k] + (s64)t * i0) >> 12); } irs(f, m[0], m[1], m[2], lm); rgb(f); }
GI void cfog(u32 *f, int lm) { u32 c = D[6]; int v[3], k; for (k = 0; k < 3; k++) v[k] = (int)(c >> 8 * k & 255) * (int)D[9 + k] << 4; fog(f, v, lm); }
#define NCOL(op, n, last) void gte_##op(void) { u32 f = 0; int k; for (k = 0; k < n; k++) { mvmva(1, 1, k, 3, 1); mvmva(1, 2, 3, 1, 1); last; } C[31] = f; }
NCOL(0x0c8041e, 1, irs(&f, D[25], D[26], D[27], 1); rgb(&f)) NCOL(0x0d80420, 3, irs(&f, D[25], D[26], D[27], 1); rgb(&f)) NCOL(0x108041b, 1, ccol(&f)) 
#ifdef GTETEST
#define gte_0x118043f ncctOld
NCOL(0x118043f, 3, ccol(&f))
#undef gte_0x118043f
#endif
/* The same as ccol for three normals, the bodies of the cars: what is only read by the next step stays in the registers */
#define IR0(v) ((v) < 0 ? 0 : (v) > 0x7fff ? 0x7fff : (v))
void gte_0x118043f(void) { u32 l0 = C[8], l1 = C[9] >> 16 | C[10] << 16, l3 = C[11], c0 = C[16], c1 = C[17] >> 16 | C[18] << 16, c3 = C[19], rgbc = D[6], out[3], f = 0; int la = (short)C[9], lb = (int)C[10] >> 16, lc = (short)C[12], ca = (short)C[17], cb = (int)C[18] >> 16, cc = (short)C[20], br = C[13], bg = C[14], bb = C[15], k, r = 0, g = 0, b = 0;
	int cr = rgbc & 255, cg = rgbc >> 8 & 255, cu = rgbc >> 16 & 255;
	for (k = 0; k < 3; k++) { u32 xy = D[k * 2]; int z = (short)D[k * 2 + 1], x, y; s64 p = row(l0, xy, la, z), q = row(l1, xy, lb, z), s = row(l3, xy, lc, z);
		x = (int)(p >> 12); y = (int)(q >> 12); z = (int)(s >> 12); x = IR0(x); y = IR0(y); z = IR0(z); xy = x | y << 16;
		r = (int)((row(c0, xy, ca, z) + ((s64)br << 12)) >> 12); g = (int)((row(c1, xy, cb, z) + ((s64)bg << 12)) >> 12); b = (int)((row(c3, xy, cc, z) + ((s64)bb << 12)) >> 12);
		r = cr * IR0(r) >> 8; g = cg * IR0(g) >> 8; b = cu * IR0(b) >> 8;                     /* 0..7f7f: never out of range for IR */
		{ u32 r4 = r >> 4, g4 = g >> 4, b4 = b >> 4; if (r4 > 255) { r4 = 255; f |= 1 << 21; } if (g4 > 255) { g4 = 255; f |= 1 << 20; } if (b4 > 255) { b4 = 255; f |= 1 << 19; } out[k] = r4 | g4 << 8 | b4 << 16 | (rgbc & 0xff000000u); } }
	D[25] = D[9] = r; D[26] = D[10] = g; D[27] = D[11] = b; D[20] = out[0]; D[21] = out[1]; D[22] = out[2]; C[31] = f; }
 NCOL(0x0e80413, 1, cfog(&f, 1)) NCOL(0x0f80416, 3, cfog(&f, 1))
void gte_0x138041c(void) { u32 f = 0; mvmva(1, 2, 3, 1, 1); ccol(&f); C[31] = f; }
void gte_0x1280414(void) { u32 f = 0; mvmva(1, 2, 3, 1, 1); cfog(&f, 1); C[31] = f; }
void gte_0x0680029(void) { u32 f = 0; cfog(&f, 0); C[31] = f; }
void gte_0x0980011(void) { u32 f = 0; int v[3], k; for (k = 0; k < 3; k++) v[k] = (int)D[9 + k] << 12; fog(&f, v, 0); C[31] = f; }
GI void avsz(int s, int w) { s64 a = (s64)s * (short)w; int v = (int)(a >> 12); D[24] = (u32)a; C[31] = 0; if (v < 0 || v > 0xffff) { C[31] = FE | 1 << 18; v = v < 0 ? 0 : 0xffff; } D[7] = v; }
void gte_0x158002d(void) { avsz(D[17] + D[18] + D[19], C[29]); }
void gte_0x168002e(void) { avsz(D[16] + D[17] + D[18] + D[19], C[30]); }
void gte_0x0f8002a(void) { u32 f = 0; dpc(&f, D[20]); dpc(&f, D[20]); dpc(&f, D[20]); C[31] = f; }
GI void sqr(int sh) { u32 f = 0; int a = (short)D[9], b = (short)D[10], c = (short)D[11]; irs(&f, a * a >> sh, b * b >> sh, c * c >> sh, 1); C[31] = f; }
void gte_0x0a00428(void) { sqr(0); }
void gte_0x0a80428(void) { sqr(12); }
GI void op(int sh) { u32 f = 0; int a = (short)D[9], b = (short)D[10], c = (short)D[11], d1 = (short)C[0], d2 = (short)C[2], d3 = (short)C[4]; irs(&f, (c * d2 - b * d3) >> sh, (a * d3 - c * d1) >> sh, (b * d1 - a * d2) >> sh, 0); C[31] = f; }
void gte_0x170000c(void) { op(0); }
void gte_0x178000c(void) { op(12); }
GI void gp(int sf, int add) { u32 f = 0; int i0 = (short)D[8], sh = sf * 12; s64 a = (short)D[9] * i0, b = (short)D[10] * i0, c = (short)D[11] * i0; if (add) { a += (s64)(int)D[25] << sh; b += (s64)(int)D[26] << sh; c += (s64)(int)D[27] << sh; } irs(&f, (int)(a >> sh), (int)(b >> sh), (int)(c >> sh), 0); rgb(&f); C[31] = f; }
void gte_0x190003d(void) { gp(0, 0); }
void gte_0x090003d(void) { gp(0, 0); }
void gte_0x098003d(void) { gp(1, 0); }
void gte_0x198003d(void) { gp(1, 0); }
void gte_0x1a0003e(void) { gp(0, 1); }
void gte_0x1a8003e(void) { gp(1, 1); }
#ifdef GAME_GTE
#include GAME_GTE                                                       /* games/<name>/gte_<name>.c: the game's own routines rewritten */
#else
#ifdef PCTEST
int g_checkW;
#endif
#endif
#ifndef GAME_VIEW
NOSAVED int g_view;
#endif

#ifdef JIT                                                              /* every command by its number, for the translator: jit.c */
#define GF(n) { n, gte_##n },
static const struct { unsigned op; void (*f)(void); } s_ops[] = {
#include "gteops.h"
GTE_EXTRA(GF) };
#undef GF
/* bits 20 to 24 mean nothing to the chip: the same command with the same shift; matrix commands of any form go through jit_gteAny */
void (*jit_gte(unsigned op))(void) { static const unsigned M[4] = { ~0u, 0x8043f, 0x8003f, 0x3f }; unsigned i, k; for (k = 0; k < 4; k++) { if (k && (op & 63) == 0x12) break; for (i = 0; i < sizeof s_ops / sizeof *s_ops; i++) if (!((s_ops[i].op ^ op) & M[k])) return s_ops[i].f; } return 0; }
void hle_log(const char *f, ...); void jit_gteAny(unsigned op) { static int n; if ((op & 63) == 0x12) { mvmva(op >> 19 & 1, op >> 17 & 3, op >> 15 & 3, op >> 13 & 3, op >> 10 & 1); return; } if (n++ < 20) hle_log("geometry command %x is missing\n", op); }
#endif
