/* Any disc: finds the program on it, recognises Sony's library in it (psyq.c) and puts the engine's functions in its place; the rest is translated while it runs (jit.c) */
#include "../src/psyq.h"
static u32 s_varA[9];
#include "st.c"
#include "bios.c"
unsigned g_libEntry, g_libLba, g_libStack, g_libFrom, g_libTo, g_libA[4];
#define X(n) void h_##n(C *);
#include "names.inc"
#undef X
#define X(n) { #n, h_##n },
static const struct { const char *n; Fn f; } s_nm[] = {
#include "names.inc"
};
#undef X
enum { NNAMES = sizeof s_nm / sizeof *s_nm, HOOKS = 600 }; static const char *const s_var[] = { "GEnv", "SsSeqCalledTbyT", "_spu_rev_startaddr", "_spu_tsa", "SetDrawEnv", "DsInit", "CdInit", "_spu_transferCallback", "_spu_IRQCallback" };
static HookEnt s_hook[HOOKS]; static int s_nhook; static char s_exe[64];
const OvlEnt g_ovl[] = { { "f", 0, 0, 0 } }; const int g_novl = 1; const LbaEnt g_lba[] = { { -1, 0 } };
static int eq(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; } static int up(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int any_want(const char *s) { int i; for (i = 0; i < NNAMES; i++) if (eq(s, s_nm[i].n)) return i; for (i = 0; i < 9; i++) if (eq(s, s_var[i])) return NNAMES + i; return -1; }
static void any_out(void *x, u32 a, int n, int hook) { if (!hook) { if (n < NNAMES) { if (eq(s_nm[n].n, "DsInit")) s_varA[5] = a; if (eq(s_nm[n].n, "CdInit")) s_varA[6] = a; } if (n >= NNAMES && !s_varA[n - NNAMES]) s_varA[n - NNAMES] = a; return; } if (n >= NNAMES) return; if (s_nhook && s_hook[s_nhook - 1].a == a) s_nhook--; if (s_nhook < HOOKS) { s_hook[s_nhook].a = a; s_hook[s_nhook].o = 0; s_hook[s_nhook++].f = s_nm[n].f; } }
JitFn jit_hook(u32 a) { if (a < 0x100) return a == 0xa0 ? bios_a : a == 0xb0 ? bios_b : a == 0xc0 ? bios_c : 0; int l = 0, h = s_nhook - 1; while (l <= h) { int m = (l + h) >> 1; if (s_hook[m].a == a) return s_hook[m].f; if (s_hook[m].a < a) l = m + 1; else h = m - 1; } return 0; }
/* the library in the program that lies at lo ... hi now */
static void any_scan(u32 lo, u32 hi) {
	int h, n, r; void *sig; static const char *const file = "psyq.sig"; char p[300]; plat_res(p, sizeof p, file); h = p_open(p, 0); if (h < 0) { hle_log("library: %s is missing\n", p); return; } n = p_size(h); sig = p_alloc(n); if (!sig) { p_close(h); hle_log("library: no memory\n"); return; } p_read(h, 0, sig, n); p_close(h);
	s_nhook = 0; memset(s_varA, 0, sizeof s_varA); r = psyq_run(sig, (u32 *)PM(lo), (hi - lo) >> 2, lo, any_want, any_out, 0); p_free(sig); hle_log("library: %d objects known, %d functions replaced, %s\n", r, s_nhook, s_varA[5] ? "libds" : s_varA[6] ? "libcd" : "no disc library");
	for (n = 0; n < 4; n++) g_libA[n] = s_varA[n]; if (s_varA[4]) { u32 a; for (a = s_varA[4]; a < s_varA[4] + 0x800 && a < hi - 4; a += 4) { u32 w = L32(a), v = L32(a + 4); if (w >> 26 == 15 && v >> 26 == 33 && (v >> 21 & 31) == (w >> 16 & 31)) { LIB_GEnv = (w << 16) + (s16)v - 4; break; } } } }
/* functions too short to be recognised: the setter of a callback right behind a known function */
static void any_add(u32 a, Fn f) { int i; if (jit_hook(a) || s_nhook >= HOOKS) return; for (i = s_nhook++; i > 0 && s_hook[i - 1].a > a; i--) s_hook[i] = s_hook[i - 1]; s_hook[i].a = a; s_hook[i].o = 0; s_hook[i].f = f; }
static void any_behind(Fn known, Fn next, u32 hi) { int i; u32 a, e; for (i = 0; i < s_nhook && s_hook[i].f != known; i++) ; if (i == s_nhook) return; a = s_hook[i].a; e = a + 0x400; for (; a < e && a < hi - 32 && L32(a) != 0x03e00008u; a += 4) ; for (a += 8; a < hi - 32 && !L32(a); a += 4) ;
	if (L32(a) >> 16 == 0x3c02 && L32(a + 4) >> 16 == 0x8c42 && L32(a + 8) >> 16 == 0x3c01 && L32(a + 12) == 0x03e00008u && L32(a + 16) >> 16 == 0xac24) { any_add(a, next); hle_log("library: a callback at %x\n", a); } }
/* the end of the program's code: behind the last function that is called (limits() in tools/prepare.py) */
static u32 any_end(u32 lo, u32 hi) { u32 a, t, top = lo, b; for (a = lo; a < hi; a += 4) { u32 w = L32(a); if (w >> 26 == 3) { t = 0x80000000u | (w & 0x3ffffff) << 2; if (t > top && t < hi - 16 && L32(t) >> 16 == 0x27bd) top = t; } }
#define ISJR(w) (((w) & 0xfc1fffffu) == 8)
	for (a = top; a < hi - 4 && !ISJR(L32(a)); a += 4) ; a += 8; while (a < hi - 16) { for (b = a; b < hi - 8 && !L32(b) && b - a < 16; b += 4) ; if (L32(b) >> 16 != 0x27bd || !(L32(b) & 0x8000)) break; while (b < hi - 8 && !ISJR(L32(b))) b += 4; a = b + 8; } return a; }
/* the disc's own directory; name with / between folders. Returns the first sector, 0: not there */
static int any_file(const char *name, int *size) { static NOSAVE u8 v[2352]; int lba, len, i, j; if (p_read(s_disc, 16 * 2352, v, 2352) != 2352 || v[24 + 1] != 'C' || v[24 + 2] != 'D') return 0; lba = v[24 + 158] | v[24 + 159] << 8 | v[24 + 160] << 16; len = v[24 + 166] | v[24 + 167] << 8 | v[24 + 168] << 16;
	for (;;) { int found = 0, k; for (i = 0; i < len && !found && i < 200 * 2048; i += 2048) { u8 *d; if (p_read(s_disc, (lba + (i >> 11)) * 2352, v, 2352) != 2352) return 0; for (d = v + 24; d < v + 24 + 2048 - 34 && d[0]; d += d[0]) { int n = d[32]; for (j = 0; j < n && d[33 + j] != ';' && up(d[33 + j]) == up(name[j]); j++) ; if ((j == n || d[33 + j] == ';') && (!name[j] || name[j] == '/')) { k = d[2] | d[3] << 8 | d[4] << 16; len = d[10] | d[11] << 8 | d[12] << 16 | d[13] << 24; found = 1; lba = k; name += j; break; } } } if (!found) return 0; if (!*name) { *size = len; return lba; } name++; } }
static int any_setup(void) {
	static NOSAVE u8 h[2352]; int lba, n, i, j; u32 a, e; char name[64] = "PSX.EXE"; g_libStack = 0x801fff00u;
	lba = any_file("SYSTEM.CNF", &n); if (lba && p_read(s_disc, lba * 2352, h, 2352) == 2352) { u8 *s = h + 24, *z = s + (n < 2000 ? n : 2000); *z = 0; for (; s < z; s++) { if (up(s[0]) == 'B' && up(s[1]) == 'O' && up(s[2]) == 'O' && up(s[3]) == 'T') { while (s < z && *s != ':' && *s != '\n') s++; if (*s != ':') continue; s++; while (*s == '\\' || *s == '/') s++; for (i = 0; i < 63 && s[i] > ' ' && s[i] != ';'; i++) name[i] = s[i] == '\\' ? '/' : s[i]; name[i] = 0; }
			if (up(s[0]) == 'S' && up(s[1]) == 'T' && up(s[2]) == 'A' && up(s[3]) == 'C' && up(s[4]) == 'K') { a = 0; for (s += 5; s < z && (*s == ' ' || *s == '=' || *s == '\t'); s++) ; for (; ; s++) { int c = up(*s); if (c >= '0' && c <= '9') c -= '0'; else if (c >= 'A' && c <= 'F') c -= 'A' - 10; else break; a = a << 4 | c; } if ((a & 0x1fffff) > 0x10000) g_libStack = (a & 0x1ffffc) | 0x80000000u; } } }
	lba = any_file(name, &n); if (!lba || p_read(s_disc, lba * 2352, h, 2352) != 2352 || memcmp(h + 24, "PS-X EXE", 8)) { hle_log("no PlayStation program %s on this disc\n", name); return 2; }
	for (i = 0; i < 63 && name[i]; i++) s_exe[i] = name[i]; g_libLba = lba; g_libEntry = *(w32 *)(h + 24 + 0x10); a = *(w32 *)(h + 24 + 0x18); e = a + *(w32 *)(h + 24 + 0x1c); hle_log("program %s at %d: %x to %x, start %x, stack %x\n", name, lba, a, e, g_libEntry, g_libStack);
	if ((a & 0x1fffff) < 0x8000 || (a & 0x1fffff) + (e - a) > 0x200000) return 2; discRead(lba + 1, a, (e - a) >> 11); any_scan(a, e); j = 0;
#ifdef ANYDS
	if (s_varA[6] && !s_varA[5]) return 3;
#else
	if (s_varA[5]) return 3;
#endif
	
#ifndef ANYDS
	any_behind(h_CdReadSync, h_CdReadCallback, e);
#endif
	 g_libFrom = any_end(a, e); g_libTo = e; hle_log("code to %x\n", g_libFrom); return 0; }
static int game_where(void) { return 0; }
static void game_sizes(void) { }
static void game_start(void) { }
#ifndef PHONE
static int game_film(const char *n) { (void)n; return 0; }
#endif
const char *game_place(int l) { (void)l; return "Game"; }
