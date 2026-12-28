/* libcd for any game: what a drive answers. Sectors go to the game's ready callback or wait for CdReady; voices and music in the XA format go to the sound */
int cdda_room(void); void xa_start(int), xa_stop(void), xa_sector(const u8 *);
#define CDRES 0x8000e010u
static struct { int on, lba, xa, end, fresh, mode, file, chan, last; } s_rd; static NOSAVE u8 s_rdb[16][2352]; static NOSAVED int s_rdAt = -1; static NOSAVE int s_rdN, s_rdCur; static u32 s_syncCb, s_readCb, s_secOfs; static int s_syncDue, s_readDue; 
#ifdef ANYGAME
static void st_begin(int lba);
#else
static void st_begin(int lba) { (void)lba; }                          /* films are played by film.c */
#endif

static void rd_stop(void) { if (s_rd.on && s_rd.xa) xa_stop(); s_rd.on = 0; s_rd.fresh = 0; }
static void rd_go(int lba) { rd_stop(); cd_pause(); s_rd.on = 1; s_rd.lba = lba; s_rd.fresh = 0; s_rd.xa = (s_rd.mode & 0x40) != 0; if (s_rd.xa) xa_start(4000); }
static const u8 *rd_get(int lba) { if (lba < s_rdAt || lba >= s_rdAt + s_rdN) { s_rdAt = lba; s_rdN = d_read(lba * 2352, s_rdb, sizeof s_rdb) / 2352; if (s_rdN <= 0) { s_rdN = 0; return 0; } } return s_rdb[lba - s_rdAt]; }
/* The drive goes on turning when the game has what it wanted, and the game lets those sectors go by. A data sector is therefore only fetched when the game asks for its bytes (CdGetSector), and sectors nobody wants come at the console's pace (IDLE_SECS a blank) and not as fast as the processor can */
enum { IDLE_SECS = 2 }; static NOSAVE int s_took, s_idleN, s_idleAt;
/* the next sector is there (1); 0: not yet */
static int rd_step(void) { int n = 0; while (s_rd.on && !s_rd.fresh && n++ < 64) { const u8 *r; if (s_rd.xa && cdda_room() < 4100) return 0;
#ifndef ANYGAME
		if (s_rd.xa) { r = d_sub(s_rd.lba); if (r && r[2] & 4 && s_rd.mode & 8 && (r[0] != s_rd.file || r[1] != s_rd.chan)) { s_rd.lba++; continue; }      /* of the voices beside each other only the wanted one is unpacked */
			if (r) { static NOSAVE u8 one[2352]; if (d_read(s_rd.lba * 2352, one, 2352) != 2352) r = 0; else { s_rd.lba++; if (one[18] & 4) { xa_sector(one); continue; } memcpy(s_rdb[0], one, 2352); s_rdAt = s_rdCur = s_rd.lba - 1; s_rdN = 1; s_secOfs = s_rd.mode & 0x20 ? 12 : 24; s_rd.fresh = 1; return 1; } } } else
#endif
#ifndef ANYGAME
		if (!s_rd.xa) { if ((unsigned)(s_rd.lba + 1) * 2352u > (unsigned)d_size()) { hle_log("disc: end at %d\n", s_rd.lba); rd_stop(); return 0; } s_rdCur = s_rd.lba++; s_secOfs = s_rd.mode & 0x20 ? 12 : 24; s_rd.fresh = 1; return 1; }
#endif
		r = rd_get(s_rd.lba); if (!r) { hle_log("disc: end at %d\n", s_rd.lba); rd_stop(); return 0; } s_rd.lba++;
		if (s_rd.xa && r[18] & 4) { if (!(s_rd.mode & 8) || (r[16] == s_rd.file && r[17] == s_rd.chan)) xa_sector(r); continue; } s_rdCur = s_rd.lba - 1; s_secOfs = s_rd.mode & 0x20 ? 12 : 24; s_rd.fresh = 1; } return s_rd.fresh; }
static void cdres(int lba) { memset(P(CDRES), 0, 8); S8(CDRES, s_rd.on ? 0x22 : 2); (void)lba; }
/* the answer CdSync gives: after CdlGetlocL where the drive reads, else its state */
static void cdres2(void) { cdres(0); if (s_rd.last == 0x10) setmsf(CDRES, s_rd.on ? s_rd.lba : s_set); }
static void cdx_poll(void) { int n = 0; while (s_syncDue > 0 && n++ < 8) { s_syncDue--; if (s_syncCb) { cdres(0); guest(s_syncCb, 2, CDRES); } } while (s_readDue && n++ < 16) { s_readDue = 0; if (s_readCb) { cdres(0); guest(s_readCb, 2, CDRES); } }
	if (s_idleAt != s_vb) { s_idleAt = s_vb; s_idleN = 0; }
	n = 0; while (s_rd.on && (s_rdyCb || s_rd.xa) && n++ < 16 && (s_rd.xa || s_idleN < IDLE_SECS) && rd_step()) { if (!s_rdyCb) { s_rd.fresh = 0; continue; } s_rd.fresh = 0; s_took = 0; cdres(0); guest(s_rdyCb, 1, CDRES); if (!s_took) s_idleN++; } }
static void cdx(C *c, int sync) { int k = A0 & 255, i; u32 o = A2; if (o) { memset(P(o), 0, 8); S8(o, s_rd.on ? 0x22 : 2); } V0 = 1;
	switch (k) { case 2: if (A1) s_set = msf(A1); break; case 3: if (A1) { i = msf(A1); if (i >= 0) s_set = i; } rd_stop(); cd_play(s_set); break; case 6: case 0x1b: if (A1) s_set = msf(A1); if (s_rd.mode & 0x100) st_begin(s_set); else rd_go(s_set); break;
	case 8: case 9: case 10: s_set = s_rd.on ? s_rd.lba : s_set; rd_stop(); ST_STOP cd_pause(); if (k == 10) s_rd.mode = 0; break; case 0xd: if (A1) { s_rd.file = L8(A1); s_rd.chan = L8(A1 + 1); } break; case 0xe: if (A1) s_rd.mode = L8(A1); break; case 0x15: case 0x16: if (A1) s_set = msf(A1); rd_stop(); break;
	case 0x10: if (o) { const u8 *r = rd_get(s_rd.on ? s_rd.lba : s_set); if (r) memcpy(P(o), r + 12, 8); } break; case 0x11: if (o) { i = s_rd.on ? s_rd.lba : s_cd.on ? s_trk0[s_cd.track] + s_cd.at : s_set; S8(o, s_cd.on ? BCD(s_cd.track) : 1); S8(o + 1, 1); setmsf(o + 2, i - 150 < 0 ? 0 : i - 150); setmsf(o + 5, i); } break;
	case 0x13: if (o) { S8(o + 1, 1); S8(o + 2, BCD(s_ntrk)); } break; case 0x14: if (o) { int t = A1 ? UNB(L8(A1)) : 0; setmsf(o + 1, t > 0 && t <= s_ntrk ? s_trk0[t] : s_trk0[s_ntrk + 1]); } break; }
	s_rd.last = k; if (sync && s_syncDue < 4) s_syncDue++; }
H(CdInit) { rd_stop(); s_syncCb = s_readCb = s_rdyCb = 0; s_rd.mode = 0; V0 = 1; } H(CdReset) { rd_stop(); s_rd.mode = 0; V0 = 1; } H(CdControl) { cdx(c, 1); } H(CdControlF) { A2 = 0; cdx(c, 1); } H(CdControlB) { cdx(c, 0); hle_poll(); } H(CdSync) { hle_poll(); if (A1) cdres2(), memcpy(P(A1), P(CDRES), 8); V0 = 2; }
H(CdSyncCallback) { V0 = s_syncCb; s_syncCb = A0; } H(CdReadCallback) { V0 = s_readCb; s_readCb = A0; } H(CdLastCom) { V0 = s_rd.last; }
H(CdReady) { hle_poll(); if (A1) cdres(0), memcpy(P(A1), P(CDRES), 8); if (s_rd.on && !s_rdyCb) { if (rd_step()) { s_rd.fresh = 0; V0 = 1; return; } hle_wait(); } V0 = 0; }
H(CdGetSector) { const u8 *r = rd_get(s_rdCur); int n = A1 * 4; if (n > 64) s_took = 1; if (r) { if (s_secOfs + n > 2352) n = 2352 - s_secOfs; if (n > 0) { memcpy(P(A0), r + s_secOfs, n); s_secOfs += n; NEWCODE(A0, n); } } V0 = 1; } H(CdDataSync) { V0 = 0; }
H(CdRead) { int n = A0, m = A2, i; u32 to = A1; int z = m & 0x20 ? 2340 : m & 0x10 ? 2328 : 2048, of = m & 0x20 ? 12 : 24; rd_stop(); CD_READING NEWCODE(to, n * z);  s_rd.mode = m;
	if (z == 2048) { if (discRead(s_set, to, n)) { ovl_loaded(s_set, to); GAME_READ(s_set, to, n) } else hle_log("read failed\n"); } else for (i = 0; i < n; i++) { const u8 *r = rd_get(s_set + i); if (r) memcpy(P(to + i * z), r + of, z); } s_set += n; s_readDue = 1; V0 = 1; }
H(CdReadSync) { hle_poll(); if (A1) S8(A1, 2); V0 = 0; } H(CdReadBreak) { V0 = 1; }
