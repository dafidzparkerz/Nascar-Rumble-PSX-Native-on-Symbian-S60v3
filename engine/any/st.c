/* Films as the library offers them, so that every game's own player works: pictures come from the disc sector by sector (libcd/libds St...), the chip that unpacks them is mdec_out() in film.c (libpress DecDCT...).
   Ring: 32 bytes of header for each sector, then 2016 of data. A picture always lies in one piece. */
void xa_start(int), xa_stop(void), xa_sector(const u8 *); int mdec_out(const u16 **p, const u16 *e, u8 *o, int mode, int n); void mdec_quant(const u8 *zz);
enum { STQ = 32 }; static struct { int no, at, n, state; u32 got; } s_sq[STQ];      /* state: 0 free, 1 filling, 2 whole, 3 given to the game */
static struct { u32 ring; int size, on, lba, pos, start, end, f1, f2, head, put, lag; u64 t0; } s_st; static NOSAVE u8 s_stb[8][2352]; static NOSAVE int s_stAt, s_stN;
static void st_clear(void) { memset(s_sq, 0, sizeof s_sq); s_st.head = s_st.put = 0; s_st.pos = 0; }
static void st_stop(void) { if (s_st.on) { s_st.on = 0; xa_stop(); hle_log("film: stopped at %d\n", s_st.lba); } }
static void st_go(int lba) { st_clear(); s_st.on = 1; s_st.lba = lba; s_st.t0 = now(); s_stN = 0; xa_start(8000); hle_log("film: from %d, ring %x with %d sectors\n", lba, s_st.ring, s_st.size); }
/* room for n sectors in one piece after the last picture; -1: none */
static int st_room(int n) { int i, p = s_st.pos, t; if (n > s_st.size) return -1; for (t = 0; t < 2; t++) { if (p + n <= s_st.size) { for (i = 0; i < STQ && !(s_sq[i].state && s_sq[i].at < p + n && s_sq[i].at + s_sq[i].n > p); i++) ; if (i == STQ) return p; } p = 0; } return -1; }
/* 1: used, 0: no room now */
static int st_sector(const u8 *r) { const u16 *h = (const u16 *)(r + 24); int k, n, no, i, q; if (r[18] & 4) { xa_sector(r); return 1; } if (h[0] != 0x0160) return 1; k = h[2]; n = h[3]; no = *(const int *)(r + 32); if (!n || k >= n || n > 32 || (s_st.start && no < s_st.start)) return 1;
	i = s_st.put; if (!(s_sq[i].state == 1 && s_sq[i].no == no)) { if (s_sq[i].state == 1) s_sq[i].state = 0; else if (s_sq[i].state) { i = (i + 1) % STQ; if (s_sq[i].state) return 0; } if (k) return 1; q = st_room(n); if (q < 0) return 0; s_st.put = i; s_sq[i].state = 1; s_sq[i].no = no; s_sq[i].at = q; s_sq[i].n = n; s_sq[i].got = 0; s_st.pos = q + n; }
	memcpy(P(s_st.ring + 32 * (s_sq[i].at + k)), r + 24, 32); memcpy(P(s_st.ring + 32 * s_st.size + 2016 * (s_sq[i].at + k)), r + 56, 2016); s_sq[i].got |= 1u << k; if (s_sq[i].got == (n == 32 ? ~0u : (1u << n) - 1)) s_sq[i].state = 2; return 1; }
static void st_poll(void) { int due, k = 0; if (!s_st.on) return; due = (int)((now() - s_st.t0) * 3 / 20000) + 40;       /* 150 sectors a second, some of them read before */
	while (s_st.lag < due && k++ < 64) { if (s_st.lba < s_stAt || s_st.lba >= s_stAt + s_stN) { s_stAt = s_st.lba; s_stN = p_read(s_disc, s_stAt * 2352, s_stb, sizeof s_stb) / 2352; if (s_stN <= 0) { s_stN = 0; st_stop(); return; } }
		if (!st_sector(s_stb[s_st.lba - s_stAt])) { s_st.t0 = now() - (u64)((s_st.lag > 40 ? s_st.lag - 40 : 0)) * 20000 / 3; return; } s_st.lba++; s_st.lag++; } }
H(StSetRing) { s_st.ring = A0; s_st.size = A1; st_clear(); V0 = 0; } H(StClearRing) { st_clear(); V0 = 0; } H(StUnSetRing) { st_stop(); st_clear(); V0 = 0; } H(StSetMask) { V0 = 0; }
H(StSetStream) { s_st.start = A1; s_st.end = A2; st_clear(); V0 = 0; } H(StGetBackloc) { if (A0) setmsf(A0, s_st.lba); V0 = s_sq[s_st.head].no; } H(StRingStatus) { V0 = 0; }
H(StGetNext) { int i = s_st.head, t; hle_poll(); for (t = 0; t < STQ && s_sq[i].state != 2; t++) i = (i + 1) % STQ; if (t == STQ) { plat_sleep_us(1000); hle_poll(); V0 = 1; return; } s_st.head = i; s_sq[i].state = 3; S32(A0, s_st.ring + 32 * s_st.size + 2016 * s_sq[i].at); S32(A1, s_st.ring + 32 * s_sq[i].at); s_st.head = (i + 1) % STQ; V0 = 0; }
H(StFreeRing) { int i, at = (int)(A0 - s_st.ring - 32 * s_st.size) / 2016; V0 = 1; for (i = 0; i < STQ; i++) if (s_sq[i].state == 3 && at >= s_sq[i].at && at < s_sq[i].at + s_sq[i].n) { s_sq[i].state = 0; V0 = 0; return; } }
static void st_begin(int lba) { s_st.lag = 0; st_go(lba); }
#ifdef ANYDS
H(DsRead2) { if (A0) s_set = msf(A0); st_begin(s_set); V0 = 1; }
#else
H(CdRead2) { if (A0 & 0x100 || s_st.ring) st_begin(s_set); V0 = 1; }
#endif
/* ---- the chip ---- */
static struct { u32 at, end; int mode, inDone, outDone; u32 inCb, outCb; } s_md;
static const u8 s_zq[64] = { 2, 16, 16, 19, 16, 19, 22, 22, 22, 22, 22, 22, 26, 24, 26, 27, 27, 27, 26, 26, 26, 26, 27, 27, 27, 29, 29, 29, 34, 34, 34, 29, 29, 29, 27, 27, 29, 29, 32, 32, 34, 34, 37, 38, 37, 35, 35, 34, 35, 38, 38, 40, 40, 40, 48, 48, 46, 46, 56, 56, 58, 69, 69, 83 };
static void md_poll(void) { int n = 0; while ((s_md.inDone || s_md.outDone) && n++ < 64) { if (s_md.inDone) { s_md.inDone = 0; if (s_md.inCb) guest(s_md.inCb, 0, 0); } if (s_md.outDone) { s_md.outDone = 0; if (s_md.outCb) guest(s_md.outCb, 0, 0); } } }
H(DecDCTReset) { if (!A0) { mdec_quant(s_zq); s_md.inCb = s_md.outCb = 0; } s_md.at = s_md.end = 0; s_md.inDone = s_md.outDone = 0; V0 = 0; }
H(DecDCTGetEnv) { static const short d[64] = { 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139, 30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273, 27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246, 23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170, 18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205, 12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539, 6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393 }; memcpy(P(A0), s_zq, 64); memcpy(P(A0 + 64), s_zq, 64); memcpy(P(A0 + 128), d, 128); V0 = A0; }
H(DecDCTPutEnv) { mdec_quant(P(A0)); V0 = A0; }
H(DecDCTin) { s_md.at = A0 + 4; s_md.end = A0 + 4 + (L32(A0) & 0xffff) * 4; s_md.mode = A1; s_md.inDone = 1; V0 = 0; }
H(DecDCTout) { const u16 *p = (const u16 *)PM(s_md.at), *p0 = p; int by = s_md.mode & 1 ? 768 : 512; if (s_md.at) { mdec_out(&p, p + (s_md.end - s_md.at) / 2, PM(A0), s_md.mode, A1 * 4 / by); s_md.at += (u32)((const u8 *)p - (const u8 *)p0); } s_md.outDone = 1; V0 = 0; }
H(DecDCTinSync) { hle_poll(); V0 = 0; } H(DecDCToutSync) { hle_poll(); V0 = 0; } H(DecDCTinCallback) { V0 = s_md.inCb; s_md.inCb = A0; } H(DecDCToutCallback) { V0 = s_md.outCb; s_md.outCb = A0; }
