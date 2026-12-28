/* libcd: files read by CdRead, music from the disc's tracks (CdlPlay with reports) */
#define BCD(v) ((v) / 10 << 4 | (v) % 10)
#define UNB(v) (((v) >> 4) * 10 + ((v) & 15))
enum { TRACKS = 30 }; static int s_set; static NOSAVE int s_trkH[TRACKS + 1], s_trk0[TRACKS + 2];      /* first sector of each track on the disc, its 150 of silence included */ static u32 s_rdyCb; static void cdda_poll(void); static NOSAVE u8 s_sec[16][2352];
static int msf(u32 p) { return (UNB(L8(p)) * 60 + UNB(L8(p + 1))) * 75 + UNB(L8(p + 2)) - 150; }
static void setmsf(u32 p, int i) { i += 150; S8(p + 2, BCD(i % 75)); i /= 75; S8(p + 1, BCD(i % 60)); S8(p, BCD(i / 60)); }
static int discRead(int lba, u32 to, int n) { while (n > 0) { int k = n < 16 ? n : 16, i; if (d_read(lba * 2352, s_sec, k * 2352) < k * 2352) { hle_log("disc: read error at %d\n", lba); return 0; } for (i = 0; i < k; i++) memcpy(P(to + i * 2048), s_sec[i] + 24, 2048); lba += k; to += k * 2048; n -= k; cdda_poll(); } return 1; }
static void cd_play(int lba), cd_pause(void);
#if defined(ANYGAME)
static void st_stop(void);
#define ST_STOP st_stop();
#else
#define ST_STOP
#endif
static void ctl(C *c) { int k = A0 & 255; if (A1 && (k == 2 || k == 3 || k == 6 || k == 0x15 || k == 0x16)) s_set = msf(A1); if (k == 3) cd_play(s_set); if (k == 8 || k == 9) { ST_STOP cd_pause(); } if (A2) memset(P(A2), 0, 8), S8(A2, 2); V0 = 1; }
#ifndef CDX
H(CdInit) { V0 = 1; } H(CdReset) { V0 = 1; } H(CdControl) { ctl(c); } H(CdControlF) { A2 = 0; ctl(c); } H(CdControlB) { ctl(c); } H(CdSync) { hle_poll(); if (A1) S8(A1, 2); V0 = 2; } H(CdReady) { hle_poll(); if (A1) S8(A1, 2); V0 = 0; }
H(CdRead) { CD_READING NEWCODE(A1, A0 * 2048); if (discRead(s_set, A1, A0)) ovl_loaded(s_set, A1); else hle_log("read %d + %d -> %x failed\n", s_set, A0, A1); V0 = 1; } H(CdReadSync) { hle_poll(); if (A1) S8(A1, 2); V0 = 0; } H(CdReadBreak) { V0 = 1; }
#endif
H(CdReadyCallback) { V0 = s_rdyCb; s_rdyCb = A0; }
#ifndef CDX
H(CdSyncCallback) { V0 = 0; }
#endif
H(CdDataCallback) { V0 = 0; } H(CdFlush) { } H(CdSetDebug) { V0 = 0; } H(CdStatus) { V0 = 2; } H(CdMode) { V0 = 0; } 
#ifndef GAME_MIX                                                        /* else in game.c */
H(CdMix) { V0 = 1; }
#endif
/* the table of contents: number of tracks, places 0 the end, 1 ... the tracks */
static int s_ntrk; H(CdGetToc) { int i; for (i = 1; i <= s_ntrk; i++) setmsf(A0 + i * 4, s_trk0[i] + (i > 1 ? 150 : 0)); setmsf(A0, s_trk0[s_ntrk + 1]); V0 = s_ntrk; }
/* CD music. Track n: a file of 2352 byte sectors with 150 sectors of silence first */
int cdda_room(void); void cdda_push(const short *, int); static struct { int on, track, at, end, skip, loop; } s_cd;
/* read in the background: the game never waits for the card. At the end of a track the place stays there: the game sees it in the next report and starts the piece again */
static NOSAVE int busy; static void cdda_poll(void) { static NOSAVE u8 b[8 * 2352]; static int n, no; if (busy) { int got; if (!p_read_ready()) return; got = p_read_wait(); busy = 0; if (s_cd.on && no == s_cd.skip) { if (got < n * 2352) { hle_log("music: read error\n"); s_cd.on = 0; return; } s_cd.at += n; cdda_push((short *)b, n * 588); } }
	if (!s_cd.on || cdda_room() < 588 * 8) return; n = s_cd.end - s_cd.at; if (n <= 0) { if (!s_cd.loop) return; s_cd.at = 150; n = s_cd.end - 150; } if (n > 8) n = 8; no = s_cd.skip; busy = 1; p_read_start(s_trkH[s_cd.track], s_cd.at * 2352, b, n * 2352); }
static void cd_pause(void) { if (s_cd.on) xa_stop(); s_cd.on = 0; }
static void cd_play(int lba) { int t, was = s_cd.on; for (t = 2; t <= s_ntrk && lba >= s_trk0[t + 1]; t++) ; if (t > s_ntrk || lba < s_trk0[2] || s_trkH[t] < 0) { cd_pause(); hle_log("music: no track at %d\n", lba); return; } if (!was) xa_start(8000); s_cd.skip++; s_cd.track = t; s_cd.at = lba - s_trk0[t]; s_cd.end = s_trk0[t + 1] - s_trk0[t]; s_cd.on = 1; hle_log("music: track %d at %d\n", t, s_cd.at); }
/* where the music is, some times a second, for the game's function (report mode of the console's drive) */
#define REP 0x8000e000u
static void cd_report(void) { int p; if (!s_cd.on || !s_rdyCb || s_vb % 10) return; p = s_trk0[s_cd.track] + s_cd.at + (s_cd.at >= s_cd.end ? 2 : 0); S8(REP, 2); S8(REP + 1, s_cd.track); S8(REP + 2, 1); setmsf(REP + 3, p); guest(s_rdyCb, 1, REP); }
/* a file of the disc: \\FOLDER\\NAME;1 */
static int isoFind(const char *n, int *size) { static NOSAVE u8 d[2352]; int l, p, i, k; u32 at, z = 4096; if (d_read(16 * 2352, d, 2352) < 2352) return 0; at = d[24 + 158] | d[24 + 159] << 8 | d[24 + 160] << 16;
	for (;;) { int hit = 0; if (*n == '\\') n++; for (k = 0; !hit && k < (int)(z >> 11); k++) { if (d_read((at + k) * 2352, d, 2352) < 2352) return 0; for (p = 24; !hit && p < 24 + 2048 && (l = d[p]); p += l) { for (i = 0; i < d[p + 32] && n[i] == (char)d[p + 33 + i]; i++) ; if (i == d[p + 32] && (!n[i] || n[i] == '\\')) { hit = 1; z = d[p + 10] | d[p + 11] << 8 | d[p + 12] << 16 | d[p + 13] << 24; at = d[p + 2] | d[p + 3] << 8 | d[p + 4] << 16; n += i; } } }
		if (!hit) return 0; if (!*n) { *size = z; return at; } } }
#ifdef CDX
#include "../any/cdx.c"
#endif
/* disc: track 1 and its folder with track2.bin ..., or the names of all tracks with | between them */
static void disc_open(const char *disc, const char *dir) { static NOSAVE char p[300]; int i, k; const char *f = disc; for (i = 2; i <= TRACKS; i++) s_trkH[i] = -1; for (k = 0; *f && *f != '|' && k < 299; ) p[k++] = *f++; p[k] = 0; s_disc = d_open(p); if (s_disc < 0) return;
	if (*f) for (i = 2; *f == '|' && i <= TRACKS; i++) { f++; for (k = 0; *f && *f != '|' && k < 299; ) p[k++] = *f++; p[k] = 0; if (k) s_trkH[i] = p_open(p, 0); } else for (i = 2; i <= TRACKS; i++) { hle_sprintf(p, "%s/track%d.bin", dir, i); s_trkH[i] = p_open(p, 0); if (s_trkH[i] < 0) break; }
	for (s_ntrk = 1, i = 2; i <= TRACKS; i++) if (s_trkH[i] >= 0) s_ntrk = i; if (s_ntrk < DISC_TRACKS) s_ntrk = DISC_TRACKS;
	s_trk0[1] = 0; for (i = 1; i <= s_ntrk; i++) s_trk0[i + 1] = s_trk0[i] + (i == 1 ? d_size() / 2352 : s_trkH[i] >= 0 ? p_size(s_trkH[i]) / 2352 : 0); }
static void drive(void) { cdda_poll();
#ifdef CDX
	cdx_poll();
#endif
	} static void disc_tick(void) { cd_report(); } static int loading(void) { return 0; } static int disc_music(void) { return s_cd.on ? s_cd.track : 0; }
static void quiet(void) { s_cd.on = 0; if (busy) { p_read_wait(); busy = 0; } }      /* before a film: the card is free */
