/* libds: a queue of orders with answers by callback, sectors handed over one by one, speech and music as XA sectors */
#define BCD(v) ((v) / 10 << 4 | (v) % 10)
#define UNB(v) (((v) >> 4) * 10 + ((v) & 15))
static NOSAVED int s_disc = -1; static int s_set;
static int msf(u32 p) { return (UNB(L8(p)) * 60 + UNB(L8(p + 1))) * 75 + UNB(L8(p + 2)) - 150; }
static void setmsf(u32 p, int i) { i += 150; S8(p + 2, BCD(i % 75)); i /= 75; S8(p + 1, BCD(i % 60)); S8(p, BCD(i / 60)); }
/* The drive: data by DsPacket(ReadN) and a function called for every sector, voices by a filter and DsPacket(ReadS) - of the 8, 16 or 32 voices that lie sector by sector beside each other only the wanted one
   is read here -, films by DsRead2. Answers come at the next look at the clock, never inside the call: the game notes its own state after it */
/* the XA files of the disc: sectors, how many voices lie beside each other, sound to be read before it starts */
static const struct { int from, end, step, prefill; } s_xa[] = { GAME_XA };
#define RES 0x8000e000u
int cdda_room(void);
static struct { int on, lba; u32 cb; } s_dr; static struct { int on, lba, step, from, end; u64 t0; } s_v; static struct { u32 cb; int loc; } s_ans[8];   /* loc: 1 the answer holds the place at 0 (GetlocL), 2 at 5 (GetlocP) */ static int s_nans, s_id, s_chan;
static NOSAVE u8 s_sec[16][2352], s_one[2352]; static NOSAVE int s_bufAt, s_bufN; static u32 s_cur; static NOSAVE int busy, s_was;           /* busy: 1 data, 2 a voice is being read in the background */
#ifdef ANYGAME                                                         /* nothing is known about the voices: the first sectors tell how they are mixed, a sector of another kind is the end */
#define VOICE_MINE && s_one[17] == s_vch
#define VOICE_END else s_v.end = s_v.lba;
static int s_vch;
#else
#define VOICE_MINE
#define VOICE_END
#endif
static int loading(void) { return s_dr.cb || s_nans; }
static void discRead(int lba, u32 to, int n) { while (n-- > 0) { p_read(s_disc, lba++ * 2352, s_sec[0], 2352); memcpy(P(to), s_sec[0] + 24, 2048); to += 2048; } s_bufN = 0; }
static void st_stop(void);
static void drive_stop(void) {
#ifdef ANYGAME
	st_stop();
#endif
	 if (s_v.on) { s_v.on = 0; xa_stop(); } s_dr.on = 0; }
static int answer(u32 cb, int loc) { if (++s_id > 0x7fff) s_id = 1; if (cb && s_nans < 8) { s_ans[s_nans].cb = cb; s_ans[s_nans++].loc = loc; } return s_id; }
static int head(void) { return s_v.on ? s_v.from + (int)((now() - s_v.t0) * 3 / 20000) : s_set; }                     /* 150 sectors a second */
static void drive(void) { int i, n = s_nans; u32 cb[8]; int loc[8];
	for (i = 0; i < n; i++) { cb[i] = s_ans[i].cb; loc[i] = s_ans[i].loc; } s_nans = 0; for (i = 0; i < n; i++) { memset(P(RES), 0, 8); if (loc[i]) setmsf(loc[i] == 2 ? RES + 5 : RES, head()); guest(cb[i], 2, RES); }
	if (busy) { int got; if (!p_read_ready()) return; got = p_read_wait(); i = busy; busy = 0;
		if (i == 1) { s_bufAt = s_was; s_bufN = got < 0 ? 0 : got / 2352; DISC_PATCH(s_was, s_sec, s_bufN) if (!s_bufN && s_dr.cb) { hle_log("disc: read error at %d\n", s_was); plat_sleep_us(20000); } } else if (s_v.on && s_was == s_v.lba) { if (got == 2352) { if (s_one[18] & 4 VOICE_MINE) xa_sector(s_one); VOICE_END } else hle_log("voice: read error\n"); s_v.lba += s_v.step; } }
	while (s_dr.on && s_dr.cb && s_dr.lba >= s_bufAt && s_dr.lba < s_bufAt + s_bufN) { s_cur = s_dr.lba++ - s_bufAt; guest(s_dr.cb, 1, RES); }
	if (busy) return; if (s_v.on && s_v.lba < s_v.end && cdda_room() >= 4100) { busy = 2; s_was = s_v.lba; p_read_start(s_disc, s_was * 2352, s_one, 2352); }
	else if (s_dr.on && s_dr.cb) { busy = 1; s_was = s_dr.lba; p_read_start(s_disc, s_was * 2352, s_sec, 16 * 2352); } }
H(DsInit) { V0 = 1; } H(DsReset) { drive_stop(); s_nans = 0; s_dr.cb = 0; V0 = 1; } H(DsClose) { } H(DsFlush) { DS_FLUSH } H(DsMix) { V0 = 1; } H(DsStatus) { V0 = 2; } H(DsQueueLen) { hle_poll(); V0 = 0; } H(DsSync) { hle_poll(); if (A1) memset(P(A1), 0, 8); V0 = 2; }
static void dsControl(C *c) { int k = A0 & 255; if (k == 0xd && A1) s_chan = L8(A1 + 1); if (k == 9 || k == 8) drive_stop(); V0 = 1; }
H(DsControl) { dsControl(c); } H(DsControlB) { dsControl(c); }
H(DsCommand) { int k = A0 & 255; if (k == 0xd && A1) s_chan = L8(A1 + 1); if (k == 9 || k == 8) drive_stop(); V0 = answer(A2, k == 0x10 ? 1 : k == 0x11 ? 2 : 0); }
H(DsPacket) { int k = A2 & 255; if (A1) s_set = msf(A1); drive_stop();
	if (k == 6) { s_dr.on = 1; s_dr.lba = s_set; }
	else if (k == 0x1b) { int t; for (t = 0; t < (int)(sizeof s_xa / sizeof s_xa[0]) && (s_set < s_xa[t].from || s_set >= s_xa[t].end); t++) ; 
#ifdef ANYGAME
		{ int j, k, n, first = -1, st = 0; t = 0; s_vch = s_chan; if (busy) { p_read_wait(); busy = 0; } for (j = 0; j < 64 && !st; j += 16) { n = p_read(s_disc, (s_set + j) * 2352, s_sec, 16 * 2352) / 2352; for (k = 0; k < n; k++) if (s_sec[k][18] & 4 && (first >= 0 || s_chan < 0 || s_sec[k][17] == s_chan)) { if (first < 0) { first = s_set + j + k; s_vch = s_sec[k][17]; } else if (s_sec[k][17] == s_vch) { st = s_set + j + k - first; break; } } if (n < 16) break; } s_bufN = 0;
			if (first < 0) hle_log("voice: none at %d, channel %d\n", s_set, s_chan); else { s_v.on = 1; s_v.step = st ? st : 8; s_v.from = s_set; s_v.end = 0x7fffffff; s_v.t0 = now(); s_v.lba = first; xa_start(5000); hle_log("voice at %d, channel %d, every %d\n", first, s_vch, st); } }
		if (1) ;
#else
		if (t == sizeof s_xa / sizeof s_xa[0]) hle_log("voice: not at %d\n", s_set);
#endif

		else { int st = s_xa[t].step; s_v.on = 1; s_v.step = st; s_v.from = s_set; s_v.end = s_xa[t].end; s_v.t0 = now(); s_v.lba = s_set + ((s_chan - (s_set - s_xa[t].from)) & (st - 1)); xa_start(s_xa[t].prefill); hle_log("voice %d at %d, %d of %d\n", t, s_set - s_xa[t].from, s_chan, st); } }
	V0 = answer(A3, 0); }
H(DsStartReadySystem) { s_dr.cb = A0; V0 = 1; } H(DsEndReadySystem) { s_dr.cb = 0; s_dr.on = 0; }
H(DsGetSector) { memcpy(P(A0), s_sec[s_cur] + 24, A1 * 4); V0 = 1; }
/* a file of the disc: \\FOLDER\\NAME;1 */
static int isoFind(const char *n, int *size) { static NOSAVE u8 d[2352]; int l, p, i, k; u32 at, z = 4096; if (p_read(s_disc, 16 * 2352, d, 2352) < 2352) return 0; at = d[24 + 158] | d[24 + 159] << 8 | d[24 + 160] << 16;
	for (;;) { int hit = 0; if (*n == '\\') n++; for (k = 0; !hit && k < (int)(z >> 11); k++) { if (p_read(s_disc, (at + k) * 2352, d, 2352) < 2352) return 0; for (p = 24; !hit && p < 24 + 2048 && (l = d[p]); p += l) { for (i = 0; i < d[p + 32] && n[i] == (char)d[p + 33 + i]; i++) ; if (i == d[p + 32] && (!n[i] || n[i] == '\\')) { hit = 1; z = d[p + 10] | d[p + 11] << 8 | d[p + 12] << 16 | d[p + 13] << 24; at = d[p + 2] | d[p + 3] << 8 | d[p + 4] << 16; n += i; } } }
		if (!hit) return 0; if (!*n) { *size = z; return at; } } }
H(DsSearchFile) { int z = 0, at = isoFind((const char *)P(A1), &z); hle_log("file %s at %d, %d bytes\n", (u32)P(A1), at, z); V0 = 0; if (!at) return; setmsf(A0, at); S8(A0 + 3, 0); S32(A0 + 4, z); V0 = A0; }
static void quiet(void) { drive_stop(); if (busy) { p_read_wait(); busy = 0; } s_bufN = 0; }
/* n bytes read at once, for games whose own loader does nothing but wait */
static void readNow(int lba, u32 to, int n) { NEWCODE(to, n); ovl_loaded(lba, to); quiet(); if ((to & 0x1fffff) + n > 0x200000) { hle_log("file: %d bytes to %x\n", n, to); n = 0; }
	while (n > 0) { int k = (n + 2047) >> 11, i, got, tries = 0; if (k > 16) k = 16; while ((got = p_read(s_disc, lba * 2352, s_sec, k * 2352)) < k * 2352 && tries++ < 20) plat_sleep_us(20000); if (got < k * 2352) { hle_log("disc: read error at %d\n", lba); break; }
		DISC_PATCH(lba, s_sec, k) for (i = 0; i < k && n > 0; i++, n -= 2048, to += 2048) memcpy(P(to), s_sec[i] + 24, n < 2048 ? n : 2048); lba += k; } }
static void disc_open(const char *disc, const char *dir) { (void)dir; s_disc = p_open(disc, 0); } static void disc_tick(void) { } static int disc_music(void) { return s_v.on; }
#ifndef ANYGAME
H(DsRead2) { V0 = 1; } H(DecDCTReset) { } H(DecDCToutCallback) { V0 = 0; } H(DecDCTvlcBuild) { } H(StSetRing) { } H(StUnSetRing) { } H(StSetStream) { }
#endif
