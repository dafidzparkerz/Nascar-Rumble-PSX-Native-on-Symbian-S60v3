/* layout MAP TRACE1 TRACE2 SECONDS SEED OUT [START]: looks for an order of the busy sections with few misses in the code cache (16 KB, 4 ways, round robin).
   MAP: the linker's map of all.o; TRACE: blocks run (address, bytes), from build/arun with TRACE=file; OUT: file and section, one a line */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef unsigned u32; enum { B0 = 0x10010000, WIN = 12 };      /* WIN: a line among the last ones used is in the cache anyway */
static struct { u32 at, size; char f[160], s[120]; } U[9000]; static int nu; static int hot[9000], nh, id[9000]; static u32 pos[9000]; static double ms[9000];
static u32 *T[2]; static long nt[2], full[2];
static int find(u32 a) { int l = 0, r = nu - 1; while (l < r) { int m = (l + r + 1) / 2; if (U[m].at <= a) l = m; else r = m - 1; } return a >= U[l].at && a < U[l].at + U[l].size ? l : -1; }
static double sim(const int *ord, int count) { static u32 tag[128][4]; static unsigned char rr[128]; double all = 0; u32 p = 0; int i, k; long j; for (i = 0; i < nh; i++) { pos[ord[i]] = p; p += (U[ord[i]].size + 31) & ~31u; }
	if (count) memset(ms, 0, sizeof ms);
	for (k = 0; k < 2; k++) { u32 m = 0; memset(tag, 255, sizeof tag); for (j = 0; j < nt[k]; j++) { u32 w = T[k][j], l = (pos[w >> 16] >> 5) + (w & 0xffff), *t = tag[l & 127]; { static u32 pg[16], at[16], now, last; u32 g = l >> 7; if (g != last) { int e, lo = 0; last = g; now++; for (e = 0; e < 16 && pg[e] != g; e++) if (at[e] < at[lo]) lo = e; if (e == 16) { pg[e = lo] = g; m += 2; } at[e] = now; } }      /* a page the processor's table does not hold (16 of them left for code) costs as much as two lines */
			if (t[0] != l && t[1] != l && t[2] != l && t[3] != l) { t[rr[l & 127]++ & 3] = l; m++; if (count) ms[w >> 16]++; } } all += m; }
	return all; }
int main(int c, char **v) { char l[600], pend[200] = ""; FILE *f = fopen(v[1], "r"); int i, k; static int o[9000], b[9000]; double best, q; time_t t0 = time(0); long n = 0, ok = 0; u32 x, y; srand(atoi(v[5]));
	while (fgets(l, 600, f)) { char s[200], w[300]; if (!strncmp(l, ".data", 5)) break; if (sscanf(l, " %199s %x %x %299s", s, &x, &y, w) == 4 && !strncmp(s, ".text", 5)) ; else if (sscanf(l, " %x %x %299s", &x, &y, w) == 3 && pend[0] && l[1] == ' ') strcpy(s, pend); else { pend[0] = 0; if (sscanf(l, " %199s", s) == 1 && !strncmp(s, ".text", 5) && l[0] == ' ') strcpy(pend, s); continue; } pend[0] = 0; if (y && !strstr(s, "(")) { U[nu].at = x; U[nu].size = y; strcpy(U[nu].s, s); strcpy(U[nu].f, strrchr(w, '/') ? strrchr(w, '/') + 1 : w); nu++; } } fclose(f);
	for (i = 1; i < nu; i++) if (U[i].at < U[i - 1].at) { printf("map out of order at %s\n", U[i].s); return 1; }
	for (k = 0; k < 2; k++) { long z, j; u32 *r; f = fopen(v[2 + k], "rb"); fseek(f, 0, 2); z = ftell(f) / 8; rewind(f); r = malloc(z * 8); fread(r, 8, z, f); fclose(f); T[k] = malloc(z * 16); for (j = 0; j < z; j++) { int u = find(r[j * 2] - B0); if (u < 0) continue; if (!id[u]) { id[u] = 1; hot[nh++] = u; } { u32 a = r[j * 2] - B0 - U[u].at, l = a >> 5, e = (a + r[j * 2 + 1] - 1) >> 5; static u32 w[WIN]; static int wi, wk; for (; l <= e; l++) { u32 q = u << 16 | l; for (wk = 0; wk < WIN && w[wk] != q; wk++) ; if (wk < WIN) continue; w[wi] = q; wi = (wi + 1) % WIN; T[k][nt[k]++] = q; } } } free(r); }
	{ int a, z; for (a = 1; a < nh; a++) for (z = a; z && hot[z] < hot[z - 1]; z--) { int t = hot[z]; hot[z] = hot[z - 1]; hot[z - 1] = t; } }
	memcpy(o, hot, sizeof o); if (c > 7 && (f = fopen(v[7], "r"))) { int m = 0, h; static char in[9000]; while (fgets(l, 600, f)) { char a[200], s[200]; if (sscanf(l, "%199s %199s", a, s) == 2) for (h = 0; h < nh; h++) if (!in[h] && !strcmp(U[hot[h]].f, a) && !strcmp(U[hot[h]].s, s)) { in[h] = 1; o[m++] = hot[h]; break; } } fclose(f); for (h = 0; h < nh; h++) if (!in[h]) o[m++] = hot[h]; }      /* a seventh name: the order to start from */
	best = sim(o, 0); printf("%d sections, %d busy, %ld + %ld blocks; as it is %.0f misses\n", nu, nh, nt[0], nt[1], best); fflush(stdout);
	for (k = 0; k < 2; k++) { full[k] = nt[k]; nt[k] /= 4; } best = sim(o, 1);                    /* looked for with a third of it, judged by all */
	while (time(0) - t0 < atoi(v[4])) { int a, z, t, tries = 0; double tot = 0, r; for (i = 0; i < nh; i++) tot += ms[o[i]]; r = tot * (rand() / (RAND_MAX + 1.0)); for (a = 0; a < nh - 1 && (r -= ms[o[a]]) > 0; a++) ; z = rand() % nh; if (z == a) continue; memcpy(b, o, sizeof b); t = b[a];
		if (rand() & 1) { b[a] = b[z]; b[z] = t; } else if (z > a) { memmove(b + a, b + a + 1, (z - a) * sizeof *b); b[z] = t; } else { memmove(b + z + 1, b + z, (a - z) * sizeof *b); b[z] = t; }
		q = sim(b, 0); n++; if (q <= best) { ok += q < best; best = q; memcpy(o, b, sizeof o); if (n % 8 == 0) sim(o, 1); } }
	for (k = 0; k < 2; k++) nt[k] = full[k]; best = sim(o, 0);
	printf("%ld tried, %ld better: %.0f misses\n", n, ok, best); f = fopen(v[6], "w"); for (i = 0; i < nh; i++) fprintf(f, "%s %s\n", U[o[i]].f, U[o[i]].s); fclose(f); return 0; }
