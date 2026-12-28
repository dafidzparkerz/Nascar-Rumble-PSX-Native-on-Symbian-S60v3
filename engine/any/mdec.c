/* the chip that unpacks film pictures, for games with a player of their own (libpress DecDCT...): mdec_out() in film.c. Taken from st.c */
int mdec_out(const u16 **p, const u16 *e, u8 *o, int mode, int n); void mdec_quant(const u8 *zz);
/* ---- the chip ---- */
static struct { u32 at, end; int mode, inDone, outDone; u32 inCb, outCb; } s_md;
static const u8 s_zq[64] = { 2, 16, 16, 19, 16, 19, 22, 22, 22, 22, 22, 22, 26, 24, 26, 27, 27, 27, 26, 26, 26, 26, 27, 27, 27, 29, 29, 29, 34, 34, 34, 29, 29, 29, 27, 27, 29, 29, 32, 32, 34, 34, 37, 38, 37, 35, 35, 34, 35, 38, 38, 40, 40, 40, 48, 48, 46, 46, 56, 56, 58, 69, 69, 83 };
static void md_poll(void) { int n = 0; while ((s_md.inDone || s_md.outDone) && n++ < 64) { if (s_md.inDone) { s_md.inDone = 0; if (s_md.inCb) guest(s_md.inCb, 0, 0); } if (s_md.outDone) { s_md.outDone = 0; if (s_md.outCb) guest(s_md.outCb, 0, 0); } } }
H(DecDCTReset) { if (!A0) { mdec_quant(s_zq); /* the functions to call stay: NASCAR Rumble sets its own first */ } s_md.at = s_md.end = 0; s_md.inDone = s_md.outDone = 0; V0 = 0; }
H(DecDCTGetEnv) { static const short d[64] = { 23170, 23170, 23170, 23170, 23170, 23170, 23170, 23170, 32138, 27245, 18204, 6392, -6393, -18205, -27246, -32139, 30273, 12539, -12540, -30274, -30274, -12540, 12539, 30273, 27245, -6393, -32139, -18205, 18204, 32138, 6392, -27246, 23170, -23171, -23171, 23170, 23170, -23171, -23171, 23170, 18204, -32139, 6392, 27245, -27246, -6393, 32138, -18205, 12539, -30274, 30273, -12540, -12540, 30273, -30274, 12539, 6392, -18205, 27245, -32139, 32138, -27246, 18204, -6393 }; memcpy(P(A0), s_zq, 64); memcpy(P(A0 + 64), s_zq, 64); memcpy(P(A0 + 128), d, 128); V0 = A0; }
H(DecDCTPutEnv) { mdec_quant(P(A0)); V0 = A0; }
H(DecDCTin) { s_md.at = A0 + 4; s_md.end = A0 + 4 + (L32(A0) & 0xffff) * 4; s_md.mode = A1; s_md.inDone = 1; V0 = 0; }
H(DecDCTout) { const u16 *p = (const u16 *)PM(s_md.at), *p0 = p; int by = s_md.mode & 1 ? 768 : 512; if (s_md.at) { mdec_out(&p, p + (s_md.end - s_md.at) / 2, PM(A0), s_md.mode, A1 * 4 / by); s_md.at += (u32)((const u8 *)p - (const u8 *)p0); } s_md.outDone = 1; V0 = 0; }
H(DecDCTinSync) { hle_poll(); V0 = 0; } H(DecDCToutSync) { hle_poll(); V0 = 0; } H(DecDCTinCallback) { V0 = s_md.inCb; s_md.inCb = A0; } H(DecDCToutCallback) { V0 = s_md.outCb; s_md.outCb = A0; }
