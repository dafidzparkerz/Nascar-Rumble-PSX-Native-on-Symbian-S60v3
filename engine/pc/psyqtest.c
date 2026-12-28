/* psyqtest SIG NAMES EXE: engine/src/psyq.c alone; tools/psyqtest.py compares it with tools/psyqid.py */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/psyq.h"
void *p_alloc(unsigned n) { return malloc(n); } void p_free(void *p) { free(p); }
static char nm[400][64]; static int nn; static unsigned at[400]; static struct { unsigned a; int n; } hk[4000]; static int nh;
static int want(const char *s) { int i; for (i = 0; i < nn; i++) if (!strcmp(s, nm[i])) return i; return -1; }
static void out(void *x, unsigned a, int n, int h) { if (!h) { if (!at[n]) at[n] = a; } else { if (nh && hk[nh - 1].a == a) nh--; hk[nh].a = a; hk[nh++].n = n; } }
static void *rd(const char *p, int *n) { FILE *f = fopen(p, "rb"); void *b; fseek(f, 0, 2); *n = ftell(f); rewind(f); b = malloc(*n + 4); fread(b, 1, *n, f); fclose(f); return b; }
int main(int c, char **v) { int n, i, r; void *sig = rd(v[1], &n); unsigned *e; FILE *f = fopen(v[2], "r"); while (fscanf(f, "%63s", nm[nn]) == 1) nn++; e = rd(v[3], &n); r = psyq_run(sig, e + 512, (n - 2048) / 4 < (int)e[7] / 4 ? (n - 2048) / 4 : (int)e[7] / 4, e[6], want, out, 0); printf("objects %d\n", r); for (i = 0; i < nh; i++) printf("H %x %s\n", hk[i].a, nm[hk[i].n]); for (i = 0; i < nn; i++) if (at[i]) printf("A %s %x\n", nm[i], at[i]); return 0; }
