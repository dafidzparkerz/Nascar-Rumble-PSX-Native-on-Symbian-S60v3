/* The disc's image: a .bin of 2352 byte sectors or the packed .cdz (cdz.h), told apart by what is inside. Included by rt.c. The packed one is read and unpacked at once, also where the .bin would be read in the background */
#include "cdz.h"
static NOSAVE Cdz s_cdz; static NOSAVE int s_isCdz; static NOSAVED int s_disc = -1; static NOSAVE struct { int pos, n; void *b; } s_dq; static NOSAVE u8 s_dhead[2352]; NOSAVED unsigned s_dskUs; NOSAVED int s_dskN;      /* time and bytes, for the log */
static int d_open(const char *p) { int h = p_open(p, 0), n; void *t; s_isCdz = 0; if (h < 0) return -1; n = cdz_tabsize(p_read, h); if (n < 0) return h; t = p_alloc(n); if (!t || cdz_open(&s_cdz, p_read, h, t)) { hle_log("disc: the packed file is damaged\n"); p_close(h); return -1; } s_isCdz = 1; hle_log("disc: packed, %d sectors\n", s_cdz.nsec); return h; }
#ifdef PHONE
#define DCLOCK (unsigned)plat_us()
#else
#define DCLOCK 0                                                         /* tests: asking for the time moves the clock on, and the game takes its random numbers from it */
#endif
int d_read(int pos, void *b, int n) { unsigned t; int r; if (!s_isCdz) return p_read(s_disc, pos, b, n); t = DCLOCK; r = cdz_read(&s_cdz, pos, b, n); s_dskUs += DCLOCK - t; s_dskN += n; return r; }
void d_read_start(int pos, void *b, int n) { if (s_isCdz) { s_dq.pos = pos; s_dq.b = b; s_dq.n = n; } else p_read_start(s_disc, pos, b, n); }
int d_read_ready(void) { return s_isCdz || p_read_ready(); }
int d_read_wait(void) { return s_isCdz ? d_read(s_dq.pos, s_dq.b, s_dq.n) : p_read_wait(); }
static int d_size(void) { static NOSAVED int of = -1, size; if (s_isCdz) return s_cdz.nsec * 2352; if (of != s_disc) { size = p_size(s_disc); of = s_disc; } return size; }
/* the sub header of a sector (file, channel, kind, coding), without unpacking anything; 0: no such sector */
static const u8 *d_sub(int lba) { if (s_isCdz) return cdz_sub(&s_cdz, lba); return p_read(s_disc, lba * 2352 + 16, s_dhead, 8) == 8 ? s_dhead : 0; }
