/* A game of the kit on S60 3rd Edition: screen, sound, vibration, keys, and the thread the game runs in. Settings and the place of the disc come from the launcher (launcher/kit.h); what differs from game to game is in gamecfg.h (tools/pack.py).
   The game's thread has a lower priority than the user interface: when a picture is ready the interface copies it to the screen at once, and the game waits for that. */
#include <eikstart.h>
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <aknutils.h>
#include <coecntrl.h>
#include <coemain.h>
#include <fbs.h>
#include <bitstd.h>
#include <bitdev.h>
#include <w32std.h>
#include <e32keys.h>
#include <e32std.h>
#include <hal.h>
#include <f32file.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>
#include <remconinterfaceselector.h>
#include <remconcoreapitarget.h>
#include <remconcoreapitargetobserver.h>
#include <hwrmvibra.h>
#include <e32property.h>
#include <hwrmpowerstatesdkpskeys.h>
#include "plat_api.h"
#include "kit.h"
#include "gamecfg.h"
extern "C" { int eng_open(const char *f); int hle_sprintf(char *o, const char *f, ...); const char *hle_where(int k); extern volatile int g_popup, g_touch, g_stateKey; extern volatile unsigned g_macKey; extern int g_direct; void hle_stack(unsigned *low, unsigned *top); extern int s_ditherOn, g_optEcho, g_optW, g_optH, g_optSkip, g_steps, g_skipped; void mem_test(unsigned *buf, unsigned (*us)(void), unsigned *out); }
#define rt_fmt hle_sprintf
typedef unsigned u32; typedef unsigned short u16;
#ifdef E6                                                    /* E6: the build for the Nokia E6 (Symbian^3, 640 x 480, touch, no soft keys) */
#define VERSION GAME_VERSION " E6"
#include "e6gl.h"
#else
#define VERSION GAME_VERSION
#endif

const TUid KUidPm = { GAME_UID };
static volatile TInt gKeys, gPause, gQuit, gDone, gHud, gFps, gMs, gUs[6], gVol = 80, gVolErr = 1, gVolCmds, gBeat, gStage, gUiStage, gSndDone, gVibDone, gVibN, gVibErr; static RThread gGame, gSnd, gUiT, gVib; static TInt gSndOn, gVibOn;
static char gMsg[260]; static TRequestStatus *volatile gWait; static TThreadId gUiId, gSndId; static RSemaphore gShown; static RFastLock gLock; static RMutex gFileLock;
static volatile TUint8 gCount[32]; static struct { const u16 *px; TInt w, h, st; } gPic;

/* ================================================================ keys ================================================================ */
enum { KKeys = KIT_KEYS };
#define BIT(n, b, k, a1, a2) b,
static const TInt KBit[KKeys] = { KIT_ACTIONS(BIT) };
static KitCfg gCfg; static TInt gSound;                     /* gSound: the stream is open or shall be */
/* what a key means: the keys the user has set first, then the second and third ones */
static TInt Action(TInt c) { TInt b = 0; for (TInt k = 0; k < 3 && !b; k++) for (TInt i = 0; i < KKeys; i++) if (gCfg.key[i][k] == c) b |= KBit[i]; return b; }

/* ================================================================ what the engine asks the system for ================================================================ */
static RFs gFs, gFsSnd; static RFile gLog; static TBool gLogOn; static TBuf8<4096> gLogBuf; static char gDir[KIT_PATH];
static void LogOut() { if (gLogOn && gLogBuf.Length()) { gLog.Write(gLogBuf); gLog.Flush(); gLogBuf.Zero(); } }
static void LogPart(const char *s) { TPtrC8 p((const TUint8 *)s); if (gLogBuf.Length() + p.Length() + 2 > gLogBuf.MaxLength()) LogOut(); if (p.Length() < 1000) gLogBuf.Append(p); }
static void LogLine(const char *s) { LogPart(s); LogPart("\r\n"); }
/* the game talks a lot: its lines stay in the buffer, only a change of program or an error is written at once (a write holds the picture up) */
extern "C" void plat_log(const char *s) { LogPart(s); if (s[0] == 'o' && s[1] == 'v' && s[2] == 'e') LogOut(); }
/* The phone refuses to vibrate (KErrLocked) while a charger is connected */
static TInt Charging() { TInt v = -1; if (RProperty::Get(KPSUidHWRMPowerState, KHWRMChargingStatus, v)) v = -1; return v; }
static void Wake() { TRequestStatus *s = gWait; if (!s) return; gWait = 0; RThread t; if (t.Open(gUiId) == KErrNone) { t.RequestComplete(s, KErrNone); t.Close(); } }
static void SetMsg(const char *s) { TInt i; for (i = 0; s[i] && i < (TInt)sizeof gMsg - 2; i++) gMsg[i] = s[i]; gMsg[i] = 0; }
static void Fail(const char *s) { LogLine(s); LogOut(); SetMsg(s); Wake(); }
/* UTF-8 with / to the system's names */
static TInt Name(const char *s, TDes &o)
{
    for (o.Zero(); *s;) {
        TUint c = (TUint8)*s++; if (c >= 0xe0) { if (!s[0] || !s[1]) return KErrBadName; c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; } else if (c >= 0xc0) { if (!s[0]) return KErrBadName; c = (c & 31) << 6 | (*s++ & 63); }
        if (c == '/' && o.Length() && o[o.Length() - 1] == '\\') continue; if (o.Length() >= o.MaxLength()) return KErrBadName; o.Append(c == '/' ? '\\' : c);
    }
    return KErrNone;
}
enum { KFiles = 24 }; static RFile gFile[KFiles]; static TUint8 gUsed[KFiles];
extern "C" int p_open(const char *path, int mode)
{
    TFileName n; TInt i, r; if (Name(path, n)) return -1; gFileLock.Wait(); for (i = 0; i < KFiles && gUsed[i]; i++) {} if (i < KFiles) gUsed[i] = 1; gFileLock.Signal(); if (i == KFiles) return -1;
    RFs &fs = RThread().Id() == gSndId ? gFsSnd : gFs;                                                 /* a file belongs to the thread that opened it */
    if (mode == 1) r = gFile[i].Replace(fs, n, EFileWrite); else r = gFile[i].Open(fs, n, mode ? EFileWrite : EFileRead | EFileShareReadersOnly); if (r) { gUsed[i] = 0; return -1; } return i;
}
extern "C" int p_read(int h, int pos, void *d, int n) { TPtr8 p((TUint8 *)d, n); return gFile[h].Read(pos, p, n) ? -1 : p.Length(); }
/* one read in the background: the file server works while the game goes on */
static TRequestStatus gRaStat; static TPtr8 gRaPtr(0, 0); static TBool gRaOn; static volatile u32 gReadUs, gSndUs;
extern "C" int p_read_wait(void) { if (!gRaOn) return -1; u32 t = User::FastCounter(); gRaOn = EFalse; User::WaitForRequest(gRaStat); gReadUs += User::FastCounter() - t; return gRaStat.Int() ? -1 : gRaPtr.Length(); }
extern "C" int p_read_ready(void) { return !gRaOn || gRaStat != KRequestPending; }
extern "C" void p_read_start(int h, int pos, void *d, int n) { if (gRaOn) p_read_wait(); gRaPtr.Set((TUint8 *)d, 0, n); gRaOn = ETrue; gRaStat = KRequestPending; gFile[h].Read(pos, gRaPtr, n, gRaStat); }
extern "C" int p_write(int h, int pos, const void *d, int n) { return gFile[h].Write(pos, TPtrC8((const TUint8 *)d, n), n) ? -1 : n; }
extern "C" int p_size(int h) { TInt n = 0; gFile[h].Size(n); return n; }
extern "C" void p_close(int h) { if (gRaOn) p_read_wait(); gFile[h].Close(); gUsed[h] = 0; }
extern "C" void plat_date(char *o, int cap) { TTime n; n.HomeTime(); TDateTime d = n.DateTime(); char b[40]; rt_fmt(b, "%02d.%02d.%d %02d:%02d", d.Day() + 1, (TInt)d.Month() + 1, d.Year(), d.Hour(), d.Minute()); TInt i; for (i = 0; b[i] && i < cap - 1; i++) o[i] = b[i]; o[i] = 0; }
extern "C" int p_remove(const char *path) { TFileName n; return Name(path, n) || gFs.Delete(n) ? -1 : 0; }
extern "C" int p_rename(const char *a, const char *b) { TFileName n, m; if (Name(a, n) || Name(b, m)) return -1; return gFs.Replace(n, m) ? -1 : 0; }
extern "C" int p_mkdir(const char *path) { TFileName n; if (Name(path, n) || n.Length() > 250) return -1; if (n.Length() && n[n.Length() - 1] != '\\') n.Append('\\'); return gFs.MkDirAll(n) ? -1 : 0; }
extern "C" int p_stat(const char *path, int *size) { TFileName n; TEntry e; if (Name(path, n) || gFs.Entry(n, e)) return 0; if (size) *size = e.iSize; return e.IsDir() ? 2 : 1; }
static TUint64 Ticks() { static TUint32 last; static TUint64 sum; TUint32 now = User::FastCounter(); sum += now - last; last = now; return sum; }
static TInt Freq() { static TInt f; if (!f && (HAL::Get(HALData::EFastCounterFrequency, f) || f <= 0)) f = 1000; return f; }
static TUint64 Real() { return Ticks() * 1000000 / (TUint)Freq(); }                                    /* game's thread only */
static TUint64 gAway;                                       /* time spent in the background: does not exist for the game */
extern "C" unsigned long long plat_us(void) { return Real() - gAway; }
static u32 p_usui() { return (u32)((TUint64)User::FastCounter() * 1000000 / (TUint)Freq()); }
static u32 gIdle; static volatile u32 gPart[3];                     /* the screen's time: our conversion, copy, update */
extern "C" void plat_snd_wait(void) { User::AfterHighRes(1000); }
extern "C" void plat_sleep_us(unsigned us) { TUint64 a = Real(); gStage = 4; User::AfterHighRes(us > 50000 ? 50000 : us); gStage = 1; gIdle += (u32)(Real() - a); }
extern "C" unsigned plat_buttons(void) { return gKeys; }
extern "C" const volatile unsigned char *plat_key_counts(void) { return gCount; }
extern "C" int plat_quit(void) { return gQuit; }
extern "C" void snd_lock(void) { gLock.Wait(); }
extern "C" void snd_unlock(void) { gLock.Signal(); }
/* ---- where the time goes on the phone: a thread looks 300 times a second where the game's thread is, and the counts go to prof.bin (tools/prof.py reads it).
   gStage: 1 game, 2 waiting for the screen, 4 sleeping */
enum { KProfN = 0x400000 >> 4 }; static TUint16 *gProf; static u32 gProfCnt[8]; static RThread gProfT; static volatile TInt gProfRun; static TUint8 *gTop, *gLow; static void ProfSave();
static u32 gCode, gCodeSize; static u32 ProfBase() { return gCode; }
struct SRegs { TUint32 r[18]; };
static TInt Prof(TAny *)
{
    SRegs g; TPckg<SRegs> p(g); u32 seed = 1, base = ProfBase();
    while (gProfRun == 1) {
        seed = seed * 1103515245 + 12345; User::AfterHighRes(2000 + (seed >> 16) % 2700); if (gPause || !gProf) continue;
        TInt st = gStage; gProfCnt[0]++; if (st == 2) { gProfCnt[1]++; continue; } if (st == 4) { gProfCnt[2]++; continue; }
        Mem::FillZ(&g, sizeof g); gGame.Context(p); u32 a = (g.r[15] - base) >> 4, b = (g.r[14] - base) >> 4; if (a < KProfN) { if (gProf[a] < 65535) gProf[a]++; } else { gProfCnt[3]++; if (b < KProfN) { gProfCnt[4]++; if (gProf[KProfN + b] < 65535) gProf[KProfN + b]++; } }
    }
    gProfRun = 3; return 0;
}
static void ProfSave()                      /* the game's thread, at the end */
{
    if (!gProf || !gProfCnt[0]) return; char b[80]; TBuf<60> n; RFile f; rt_fmt(b, "%s/prof.bin", gDir); Name(b, n); if (f.Replace(gFs, n, EFileWrite)) return; u32 h[4]; h[0] = (u32)&gt_run; h[1] = ProfBase(); h[2] = KProfN; h[3] = 320;
    f.Write(TPtrC8((TUint8 *)h, sizeof h)); f.Write(TPtrC8((TUint8 *)gProfCnt, sizeof gProfCnt)); f.Write(TPtrC8((TUint8 *)gProf, KProfN * 4)); f.Close();
}
extern "C" void p_exit(int code)                            /* only the game's thread comes here */
{
    char b[160]; if (code && !gMsg[0]) { rt_fmt(b, "The game stopped (%d). Details are in log.txt.", code); Fail(b); } if (gProfRun == 1) { gProfRun = 2; for (TInt i = 0; i < 20 && gProfRun != 3; i++) User::After(5000); } ProfSave(); LogOut(); gDone = 1; Wake(); for (;;) User::After(1000000);
}
/* the processor's speed at this moment: us for a loop of 200000 instructions */
static u32 Speed() { u32 t = p_usui(), n = 100000; __asm__ volatile("1: subs %0, %0, #1\n bne 1b\n" : "+r"(n) : : "cc"); return p_usui() - t; }
static TInt CpuMs(RThread &t) { TTimeIntervalMicroSeconds u; TInt e = t.GetCpuTime(u); return e ? e : (TInt)(u.Int64() / 1000); }
extern "C" void plat_present(const unsigned short *px, int w, int h, int st)
{
    static TInt pics, lines, told; static const char *prog; static u32 t0, wait, worst, last, slow; char b[240]; TUint64 a; gStage = 2; gBeat++;
    if (gPause) { LogLine("away"); LogOut(); a = Real(); while (gPause && !gQuit) User::After(50000); gAway += Real() - a; pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = 0; last = 0; LogLine("back"); } if (gQuit) return;
    gPic.px = px; gPic.w = w; gPic.h = h; gPic.st = st; a = Real(); Wake(); while (gShown.Wait(300000) == KErrTimedOut && !gQuit) Wake(); u32 now = (u32)plat_us(); wait += (u32)(Real() - a);
    if (last && now - last > worst) worst = now - last; last = now; u32 shown = (u32)(Real() - a); if (shown > slow) slow = shown;
    if (hle_where(0) != prog) { prog = hle_where(0); lines = 0; pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = slow = 0; gPart[0] = gPart[1] = gPart[2] = gReadUs = gSndUs = 0; }
    if (++pics == 64) {                                        /* writing to the card holds the picture up for 0.1 s: a line about every 20 s or for a hitch, written out when a level is loaded, on a pause, at the end and when 4 KB are full */
        u32 e = now - t0; if (!e) e = 1; gFps = (64000000u + e / 2) / e; gMs = e > gIdle ? (e - gIdle) / 64000 : 0;
#ifdef E6
        if (gUs[4] && !told) { told = 1; rt_fmt(b, "screen: mode %d; way %d (2 graphics chip, 3 window server, 1 bitmap); chip: step %d, error %d, %d us; window server %d us", gUs[0], gUs[4], gUs[1], gUs[5], gUs[3], gUs[2]); LogLine(b); }
#else
        if (gUs[4] && !told) { told = 1; rt_fmt(b, "screen: mode %d; way %d; %d %d us", gUs[0], gUs[4], gUs[1], gUs[3]); LogLine(b); }
#endif
        if (lines++ % 8 == 0 || worst > 250000) { TInt m = 0; HAL::Get(HALData::EMemoryRAMFree, m); rt_fmt(b, "scene %s, music %s: %d fps, busy %d ms, worst %d ms, screen %d us (%d %d %d), worst %d, free %d K, volume %d", hle_where(0), hle_where(1), gFps, gMs, worst / 1000, wait / 64, gPart[0] / 64, gPart[1] / 64, gPart[2] / 64, slow, m >> 10, gVol); LogLine(b);
            { static int steps, left; rt_fmt(b, "  game %d steps, %d pictures left out since the last line", g_steps - steps, g_skipped - left); LogLine(b); steps = g_steps; left = g_skipped; }
            { TInt q = Freq() / 1000; RThread me; rt_fmt(b, "  speed %d us, sound %d ms, card %d ms, cpu ms: game %d sound %d screen %d", Speed(), gSndUs / q, gReadUs / q, CpuMs(me), CpuMs(gSnd), CpuMs(gUiT)); LogLine(b); if (gVibN || gVibErr) { rt_fmt(b, "  vibration: %d starts, last error %d%s, charging state %d", gVibN, gVibErr, gVibErr == KErrLocked ? " (locked: charger connected?)" : "", Charging()); LogLine(b); } } }
        gReadUs = gSndUs = 0;
        pics = 0; t0 = (u32)plat_us(); wait = gIdle = worst = slow = 0; gPart[0] = gPart[1] = gPart[2] = 0;
    }
    gStage = 1;
}

/* ================================================================ the game's thread ================================================================ */
static void Info(const char *s, HALData::TAttribute a) { TInt v = -1; char b[60]; HAL::Get(a, v); rt_fmt(b, "%s %d", s, (int)v); LogLine(b); }
static char gDisc[KIT_TRACKS * KIT_PATH]; static TInt gTracks;
/* the names of all tracks with | between them, an empty one for a track that is not there */
static TBool Disc() { TInt i, j, k = 0; for (i = 0; i < KIT_TRACKS; i++) { if (i) gDisc[k++] = '|'; for (j = 0; gCfg.disc[i][j]; j++) gDisc[k++] = gCfg.disc[i][j]; if (j) gTracks++; } while (k && gDisc[k - 1] == '|') k--; gDisc[k] = 0; return gCfg.disc[0][0] != 0; }
#ifdef JIT
/* memory for code made on the phone (engine/src/jit.c) */
static RChunk gMade; extern "C" void jit_report(int all); extern "C" u32 *plat_code(int *size) { const TInt K = 0x400000; if (!gMade.Base() && gMade.CreateLocalCode(K, K)) { Fail("Not enough memory for the translated game. Please close other programs."); User::Exit(4); } *size = K; return (u32 *)gMade.Base(); }
extern "C" void plat_imb(void *a, void *b) { User::IMB_Range(a, b); }
#endif
#ifdef ANYGAME
extern "C" void plat_res(char *o, int cap, const char *name) { for (TInt d = 0; d < 4; d++) { rt_fmt(o, "%c:/resource/ps1kit/%s", "cefg"[d], name); if (p_stat(o, 0) == 1) return; } (void)cap; }
extern "C" void *p_alloc(unsigned n) { return User::Alloc(n); }
extern "C" void p_free(void *p) { User::Free(p); }
static volatile TInt gOther;                                /* the program needs the other engine: the launcher starts it */
#endif
static void Run()
{
    char b[260]; TBuf<60> n; if (gFs.Connect()) return; if (!Disc()) { Fail("Please start this game from PS1 Kit and choose the folder of your disc there."); return; } { TInt i; for (i = 0; gCfg.save[i]; i++) gDir[i] = gCfg.save[i]; gDir[i] = 0; } p_mkdir(gDir);
    rt_fmt(b, "%s/log.txt", gDir); Name(b, n); gLogOn = gLog.Replace(gFs, n, EFileWrite | EFileShareAny) == KErrNone; { unsigned lo, hi; hle_stack(&lo, &hi); gLow = (TUint8 *)lo; gTop = (TUint8 *)hi; TProcessMemoryInfo m; if (RProcess().GetMemoryInfo(m) == KErrNone) { gCode = m.iCodeBase; gCodeSize = m.iCodeSize; } }
    LogLine(GAME_TITLE " " VERSION " (PS1 Kit)");
#ifdef ANYGAME
    gCfg.title[sizeof gCfg.title - 1] = 0; rt_fmt(b, "disc: %s", gCfg.title); LogLine(b);
#endif
#ifdef JIT
    LogLine("translator: this is the version that translates on the phone");
#endif
    Info("machine", HALData::EMachineUid); Info("cpu kHz", HALData::ECPUSpeed); Info("free memory", HALData::EMemoryRAMFree);
    rt_fmt(b, "sound %d, clock %d Hz, stack %x..%x, code %x + %x, gt_run at %x, tracks %d", gSound, Freq(), (u32)gLow, (u32)gTop, gCode, gCodeSize, (u32)&gt_run, gTracks); LogLine(b); { TInt hz = 0; HAL::Get(HALData::ECPUSpeed, hz); g_optEcho = !(hz > 300000 && hz < 450000); LogLine(g_optEcho ? "echo on" : "echo off: slow processor"); } s_ditherOn = gCfg.dither; LogLine(s_ditherOn ? "dithering on" : "dithering off"); g_optSkip = gCfg.skip; LogLine(g_optSkip ? "frame skip on" : "frame skip off"); g_optW = gCfg.w; g_optH = gCfg.h; rt_fmt(b, "3D size %d x %d", g_optW, g_optH); LogLine(b);
    { u32 *m = (u32 *)User::Alloc(0x40020), t[6]; if (m) { mem_test((u32 *)(((u32)m + 31) & ~31), p_usui, t); User::Free(m); rt_fmt(b, "memory, us for 256 KB: halves %d, words %d, eights %d, halves after pld %d, read %d; picture %d", t[0], t[1], t[2], t[3], t[4], t[5]); LogLine(b); } } LogOut();
    { RFile f; rt_fmt(b, "%s/prof.on", gDir); Name(b, n); if (gCode && f.Open(gFs, n, EFileRead | EFileShareAny) == KErrNone) { f.Close(); gProf = (TUint16 *)User::AllocZ(KProfN * 4); LogLine("profiler on"); } }     /* only when a file prof.on lies in the folder of the saved games */
    gProfRun = 1; if (!gProf || gProfT.Create(_L("pmprof"), Prof, 0x2000, NULL, NULL)) gProfRun = 0; else { gProfT.SetPriority(EPriorityRealTime); gProfT.Resume(); }
#ifdef GAME_ENG
    { TInt n = 0; if (!gCfg.lang) for (TInt d = 0; !n && d < 4; d++) { rt_fmt(b, "%c:/resource/ps1kit/" GAME_NAME ".eng", "cefg"[d]); n = eng_open(b); } rt_fmt(b, "language %d, %d sectors", gCfg.lang, n); LogLine(b); }
#endif
    Ticks(); gStage = 1; TInt e = gt_run(gDisc, gDir, 0);
#ifdef ANYGAME
    if (e == 3) { LogLine("this program needs the other engine"); LogOut(); gOther = 1; return; } if (e == 2) { Fail("No PlayStation program was found on this disc."); LogOut(); return; }
#endif
    rt_fmt(b, e == 2 ? "This is not the disc of " GAME_TITLE " (" GAME_ID ") with sectors of 2352 bytes." : "The game ended (%d).", e); if (e) Fail(b); else LogLine(b); LogOut();
}
static TInt Game(TAny *) { CTrapCleanup *c = CTrapCleanup::New(); Run(); if (gLogOn) gLog.Close(); gFs.Close(); delete c; gDone = 1; Wake(); return 0; }

/* ================================================================ sound ================================================================ */
class CSound : public CBase, public MMdaAudioOutputStreamCallback
{
public:
    ~CSound() { Off(); delete iStream; }
    void On() { iWant = ETrue; iLast = 0; OpenStream(); }
    void Off() { iWant = EFalse; if (iStream && iState) iStream->Stop(); iState = 0; }
    void Poll()                                             /* ten times a second */
    {
        if (!iWant) return; if (gSound && !iState && ++iTry > 20) { iTry = 0; OpenStream(); } if (iVol != gVol) { iVol = gVol; if (iStream && iState == 2) iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); }
        if (iState != 2) {                                  /* no sound from the phone: the game's speech and music go on silently, the game waits for their ends */
            u32 t = p_usui(); if (!iLast) iLast = t; TInt n = 0; while (t - iLast >= 23220 && n++ < 10) { snd_render(iBuf[0], KLen); iLast += 23220; } if (n > 9) iLast = t;
        } else iLast = 0;
    }
    TInt iErr, iMono;
private:
    void OpenStream()
    {
        if (iState || !gSound) return; delete iStream; iStream = 0; TRAPD(e, iStream = CMdaAudioOutputStream::NewL(*this, EMdaPriorityNormal, EMdaPriorityPreferenceTime)); if (e) { iErr = e; return; }
        iSet.Query(); iSet.iSampleRate = TMdaAudioDataSettings::ESampleRate22050Hz; iSet.iChannels = TMdaAudioDataSettings::EChannelsStereo; iSet.iFlags = TMdaAudioDataSettings::ENoNetworkRouting; iState = 1; iStream->Open(&iSet);
    }
    void MaoscOpenComplete(TInt e)
    {
        if (e || !iWant) { iErr = e; iState = 0; return; } iMono = 0;
        TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsStereo)); if (e) { iErr = e; iMono = 1; TRAP(e, iStream->SetAudioPropertiesL(TMdaAudioDataSettings::ESampleRate22050Hz, TMdaAudioDataSettings::EChannelsMono)); }
        iVol = gVol; iStream->SetVolume(iStream->MaxVolume() * Max(iVol, 80) / 100); iState = 2; for (TInt i = 0; i < KBufs; i++) Feed(i);
    }
    void MaoscBufferCopied(TInt e, const TDesC8 &d) { if (e || iState != 2) return; for (TInt i = 0; i < KBufs; i++) if (d.Ptr() == (const TUint8 *)iBuf[i]) Feed(i); }
    void MaoscPlayComplete(TInt e) { iErr = e; iState = 0; iTry = 15; }
    void Feed(TInt i)
    {
        TInt16 *b = iBuf[i]; if (gPause) Mem::FillZ(b, sizeof iBuf[i]); else { u32 t0 = User::FastCounter(); snd_render(b, KLen); gSndUs += User::FastCounter() - t0; TInt v = gVol; if (v < 80) { v = v * v * 256 / 6400; for (TInt k = 0; k < KLen * 2; k++) b[k] = (TInt16)(b[k] * v >> 8); } }          /* below 80 the samples themselves get quieter, whatever the phone does with its own volume */
        if (iMono) for (TInt k = 0; k < KLen; k++) b[k] = (TInt16)((b[k * 2] + b[k * 2 + 1]) >> 1);
        iDes[i].Set((const TUint8 *)b, iMono ? KLen * 2 : KLen * 4); TRAP_IGNORE(iStream->WriteL(iDes[i]));
    }
    enum { KBufs = 5, KLen = 512 };
    CMdaAudioOutputStream *iStream; TMdaAudioDataSettings iSet; TInt16 iBuf[KBufs][KLen * 2]; TPtrC8 iDes[KBufs]; TInt iState, iTry, iVol; u32 iLast; TBool iWant;
};

/* The sound has a thread of its own. The same thread watches the game's: every 100 ms it notes where that is and copies the top of its stack,
   so that a crash or a standstill can be written down with its place (map the addresses with the .map file, "gt_run at" gives the shift). */
class CBeat : public CActive
{
public:
    CBeat() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); iT.CreateLocal(); iSound.On(); Next(); } ~CBeat() { Cancel(); iT.Close(); }
private:
    struct TArmRegs { TUint32 iR[18]; };
    void Next() { iT.After(iStatus, 100000); SetActive(); } void DoCancel() { iT.Cancel(); }
    void RunL()
    {
        if (gQuit || gDone) { iSound.Off(); CActiveScheduler::Stop(); return; }
        if (gGame.ExitType() != EExitPending) {             /* the game's thread is dead: say so instead of showing a frozen picture */
            Report("DIED"); TBuf8<30> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); char b[190]; rt_fmt(b, "The game stopped because of an error (%s %d). Please send log.txt and crash.txt from the folder Data\\ps1kit of the memory card. Press a key to leave.", (const char *)c.Ptr(), (int)gGame.ExitReason()); SetMsg(b); gDone = 1; Wake(); iSound.Off(); CActiveScheduler::Stop(); return;
        }
        Sample(); if (iPaused != gPause) { iPaused = gPause; if (iPaused) iSound.Off(); else iSound.On(); } iSound.Poll();
        if (gBeat != iLast || gPause || !gBeat) { iLast = gBeat; iStill = 0; } else if (++iStill == 100) Report("STANDS STILL"); Next();
    }
    void Sample()                                           /* the thread is alive here, so its stack can be read */
    {
        TArmRegs r; TPckg<TArmRegs> p(r); Mem::FillZ(&r, sizeof r); gGame.Context(p); if (!r.iR[15]) return; u32 *e = iSeen[iSeenN++ & 7]; e[0] = r.iR[15]; e[1] = r.iR[14]; e[2] = r.iR[13];
        TUint8 *s = (TUint8 *)r.iR[13]; if (!gTop || ((u32)s & 3) || s < gLow || s >= gTop) return; iStkN = Min((gTop - s) / 4, (TInt)KWords); Mem::Copy(iStk, s, iStkN * 4);
    }
    void Put(RFile &f, const char *s) { f.Write(TPtrC8((const TUint8 *)s)); }
    void Report(const char *why)
    {
        RFile f; TBuf<60> n; char b[240]; TArmRegs r; TPckg<TArmRegs> p(r); TInt i, k; rt_fmt(b, "%s/crash.txt", gDir); Name(b, n); if (f.Replace(gFsSnd, n, EFileWrite)) return;
        Mem::FillZ(&r, sizeof r); gGame.Context(p); { TBuf8<40> c; c.Copy(gGame.ExitCategory()); c.ZeroTerminate(); rt_fmt(b, GAME_TITLE " " VERSION " %s: picture %d, %s %s, game stage %d, screen stage %d, waiting %d; exit type %d, %s %d; sound error %d, mono %d\r\n", why, gBeat, hle_where(0), hle_where(1), gStage, gUiStage, gWait ? 1 : 0, (int)gGame.ExitType(), (const char *)c.Ptr(), (int)gGame.ExitReason(), iSound.iErr, iSound.iMono); Put(f, b); }
        rt_fmt(b, "gt_run at %x\r\n", (u32)&gt_run); Put(f, b); for (i = 0; i < 17; i++) { rt_fmt(b, " %s%d %x", i == 13 ? "sp r" : i == 14 ? "lr r" : i == 15 ? "pc r" : "r", i, (u32)r.iR[i]); Put(f, b); }
        Put(f, "\r\nseen (pc lr sp), oldest first:"); for (i = 0; i < 8; i++) { u32 *e = iSeen[(iSeenN + i) & 7]; rt_fmt(b, "\r\n %x %x %x", e[0], e[1], e[2]); Put(f, b); }
        u32 code = gCode; Put(f, "\r\nstack at the last look, addresses of code:\r\n"); for (i = k = 0; i < iStkN && k < 80; i++) if (iStk[i] - code < gCodeSize) { rt_fmt(b, " [%d] %x", i, iStk[i]); Put(f, b); k++; }
        Put(f, "\r\nlog not yet written:\r\n"); if (gLogBuf.Length()) f.Write(gLogBuf); f.Flush(); f.Close();
    }
    enum { KWords = 512 }; RTimer iT; CSound iSound; TInt iLast, iStill, iPaused, iSeenN, iStkN; u32 iSeen[8][3], iStk[KWords];
};
static TInt SoundThread(TAny *)
{
    gSndId = RThread().Id(); gFsSnd.Connect(); CTrapCleanup *c = CTrapCleanup::New(); CActiveScheduler *a = new CActiveScheduler; CActiveScheduler::Install(a); CBeat *b = 0; TRAPD(e, b = new (ELeave) CBeat); if (!e) { CActiveScheduler::Start(); delete b; } delete a; delete c; gFsSnd.Close(); gSndDone = 1; return 0;
}
static void StopSound() { if (!gSndOn) return; for (TInt i = 0; i < 60 && !gSndDone; i++) User::After(20000); if (!gSndDone) gSnd.Kill(0); gSnd.Close(); gSndOn = 0; }

/* ================================================================ vibration ================================================================ */
/* In a thread of its own: every order goes to another program of the phone and may take a while. The motor is always started for half a second only and started again in time, so it can never stay on */
class CRumble : public CActive
{
public:
    CRumble() : CActive(EPriorityStandard) { CActiveScheduler::Add(this); iT.CreateLocal(); iSteady = ETrue; Next(); } ~CRumble() { Cancel(); iT.Close(); if (iV) { TRAP_IGNORE(iV->StopVibraL()); delete iV; } }
private:
    void Next() { iT.After(iStatus, RUMBLE_MS * 1000); SetActive(); } void DoCancel() { iT.Cancel(); }
    void RunL()
    {
        if (gQuit || gDone) { CActiveScheduler::Stop(); return; }
        TInt w = rumble_tick(gPause || g_popup, iSteady), e = KErrNone; if (iRest > 0) { iRest--; Next(); return; }
        if (w && (w != iLast || ++iAge >= 6)) {
            if (!iV) TRAP(e, iV = CHWRMVibra::NewL());
            if (!e && iSteady) { TRAP(e, iV->StartVibraL(500, w)); if (e == KErrNotSupported || e == KErrArgument) { iSteady = EFalse; e = KErrNone; w = 100; TRAP(e, iV->StartVibraL(500)); } } else if (!e) TRAP(e, iV->StartVibraL(500));
            iAge = 0; if (e) { gVibErr = e; w = 0; iRest = e == KErrNotSupported ? KMaxTInt : 20; } else gVibN++;          /* switched off in the profile, or locked because it ran too long: asked again a second later */
        } else if (!w && iLast && iV) TRAP_IGNORE(iV->StopVibraL());
        iLast = w; Next();
    }
    RTimer iT; CHWRMVibra *iV; TBool iSteady; TInt iLast, iAge, iRest;
};
static TInt RumbleThread(TAny *)
{
    CTrapCleanup *c = CTrapCleanup::New(); CActiveScheduler *a = new CActiveScheduler; CActiveScheduler::Install(a); CRumble *b = 0; TRAPD(e, b = new (ELeave) CRumble); if (!e) { CActiveScheduler::Start(); delete b; } delete a; delete c; gVibDone = 1; return 0;
}
static void StopRumble() { if (!gVibOn) return; for (TInt i = 0; i < 60 && !gVibDone; i++) User::After(20000); if (!gVibDone) gVib.Kill(0); gVib.Close(); gVibOn = 0; }

/* ================================================================ screen ================================================================ */
class CView : public CCoeControl, public MRemConCoreApiTargetObserver, public MDirectScreenAccess
{
    class CReady : public CActive {                         /* the game has a picture (or has ended) */
    public: CReady(CView &v) : CActive(EPriorityHigh), iV(v) { CActiveScheduler::Add(this); } ~CReady() { Cancel(); } void Arm() { iStatus = KRequestPending; SetActive(); gWait = &iStatus; }
        void RunL() { iV.ReadyL(); } void DoCancel() { TRequestStatus *s = &iStatus; if (gWait) { gWait = 0; User::RequestComplete(s, KErrCancel); } } CView &iV; };
public:
    void ConstructL()
    {
        CreateWindowL(); SetExtentToWholeScreen(); TSize s = iCoeEnv->ScreenDevice()->SizeInPixels(); iBig = Min(s.iWidth, s.iHeight) >= 480;  iSize = iBig ? TSize(640, 480) : TSize(320, 240);
        iBmp = new (ELeave) CFbsBitmap; User::LeaveIfError(iBmp->Create(iSize, EColor64K)); iDev = CFbsBitmapDevice::NewL(iBmp); User::LeaveIfError(iDev->CreateContext(iGc)); TDisplayMode m = iCoeEnv->ScreenDevice()->DisplayMode(); gUs[0] = m; if (m == EColor16MU || m == EColor16MA || m == EColor16M) { iBmp32 = new (ELeave) CFbsBitmap; if (iBmp32->Create(iSize, EColor16MU)) { delete iBmp32; iBmp32 = 0; } } 
        LoadCfg(); Loading(); ActivateL(); iFront = ETrue;
        TRAPD(ve, VolumeKeysL()); gVolErr = ve; iStart = new (ELeave) CAsyncCallBack(TCallBack(Start, this), CActive::EPriorityLow); iStart->CallBack();                /* the game begins when the window is there */
    }
    ~CView()
    {
        if (iDirty) SaveNow(); gQuit = 1; gPause = 0; if (iOn) { for (TInt i = 0; i < 150 && !gDone; i++) { gShown.Signal(); User::After(20000); } StopSound(); StopRumble(); if (!gDone) gGame.Kill(0); gGame.Close(); }
        delete iStart; delete iRep; delete iRem;
#ifdef E6
        Leave6(); delete iSmall;
#endif
        delete iReady; if (iDsa) { iDsa->Cancel(); delete iDsa; } delete iGc; delete iDev; delete iBmp; delete iBmp32;
    }
    void Front(TBool f) { AllUp(); iFront = f; if (!f && iRep) iRep->Cancel(); if (!iOn) return; gPause = !f || iAsk;
        if (iDsa) { iDsa->Cancel(); iDsaOn = EFalse; if (f) Restart(RDirectScreenAccess::ETerminateRegion); }                  /* nothing touches the screen behind another program; the visible part is asked for again */
        if (f) DrawNow(); else if (iDirty) SaveNow(); }
    static TInt PopupKey(TInt c)                          /* in the save state window arrows, OK and back work whatever the keys are set to */
    {
        switch (c) { case EStdKeyLeftArrow: return PAD_LEFT; case EStdKeyRightArrow: return PAD_RIGHT; case EStdKeyUpArrow: return PAD_UP; case EStdKeyDownArrow: return PAD_DOWN;
            case EStdKeyDevice3: case EStdKeyEnter: case EStdKeyDevice0: return PAD_X; case EStdKeyBackspace: case EStdKeyDevice1: return PAD_TRI; } return 0;
    }
    static void Press(TInt b) { b &= ~gKeys; if (b & PAD_STATE) g_stateKey = 1;
#ifdef GAME_MAC
        if (b & PAD_MACS) g_macKey |= b & PAD_MACS;
#endif
        gKeys |= b; for (TInt i = 0; i < 16; i++) if (b >> i & 1) gCount[i]++; }                                /* the counters tell the game of presses shorter than one of its pictures */
    static void Let(TInt b) { b &= gKeys; gKeys &= ~b; for (TInt i = 0; i < 16; i++) if (b >> i & 1) gCount[16 + i]++; }
    /* Every key that is down is remembered by itself (as in the CTR port): two keys for one action do not switch each other off */
    static TInt Ms(u32 d) { u32 f = (u32)Freq(); return d / f >= 100 ? 100000 : (TInt)(d / f * 1000 + d % f * 1000 / f); }
    void AllUp() { iHeld = 0; Let(0xfffff); }
    TInt Drop(TInt c, u32 &t) { TInt i, w; for (i = 0; i < iHeld && iHeldC[i] != c; i++) {} if (i == iHeld) return 0; w = iHeldB[i]; t = iHeldT[i]; for (iHeld--; i < iHeld; i++) { iHeldC[i] = iHeldC[i + 1]; iHeldB[i] = iHeldB[i + 1]; iHeldT[i] = iHeldT[i + 1]; } return w; }
    TInt Others() { TInt o = 0; for (TInt i = 0; i < iHeld; i++) o |= iHeldB[i]; return o; }
    void KeyDown(TInt c, TInt b) { u32 t; TInt w = Drop(c, t); if (w) Let(w & ~Others()); if (iHeld < KHeld) { iHeldC[iHeld] = c; iHeldB[iHeld] = b; iHeldT[iHeld++] = User::FastCounter(); } Press(b); }
    void KeyUp(TInt c, TInt b)
    {
        u32 t = 0; TInt i, w = Drop(c, t); w = (w ? w : b) & ~Others();
        if (t && c >= EStdKeyLeftArrow && c <= EStdKeyDownArrow && Ms(User::FastCounter() - t) < 20) for (i = 0; i < 16; i++) if ((w & gKeys) >> i & 1) gCount[i]--;       /* a finger brushing over the optical navigation key is not a press */
        Let(w);
    }
    TKeyResponse OfferKeyEventL(const TKeyEvent &k, TEventCode t)
    {
        TInt c = k.iScanCode; if (c == EStdKeyNo) return EKeyWasNotConsumed;
        {
            if (!iFront && t == EEventKeyDown) Front(ETrue);        /* keys come to the program in front only: the message about it was lost */
            if (gMsg[0]) { if (t == EEventKeyDown) ExitL(); return EKeyWasConsumed; }
            if (iAsk) { if (t != EEventKeyDown) return EKeyWasConsumed; if (c == EStdKeyDevice3 || c == EStdKeyEnter) { ExitL(); return EKeyWasConsumed; } iAsk = EFalse; AllUp(); gPause = 0; return EKeyWasConsumed; }
            const TInt raw = PopupKey(c);
            if (g_popup) {
                TInt m = raw; if (!m) m = Action(c);
                if (t == EEventKeyDown) { Press(m); iRaw |= raw; } else if (t == EEventKeyUp) { u32 q; Drop(c, q); Let(m); iRaw &= ~raw; } return EKeyWasConsumed;
            }
            if (t == EEventKeyUp && (iRaw & raw)) { Let(raw); iRaw &= ~raw; }          /* pressed in the window, let go after it was closed */
            TInt b = Action(c);
            if (t == EEventKeyDown) { if (b) KeyDown(c, b); if (!b && c == EStdKeyBackspace) {       /* the way out of the game */
#ifdef E6
                u32 now = p_usui(); if (iAskT && now - iAskT < 2000000) { ExitL(); return EKeyWasConsumed; } iAskT = now | 1; return EKeyWasConsumed;     /* twice within two seconds: the chip's picture would cover a question */
#else
                iAsk = ETrue; gPause = 1; AllUp(); Say("Leave the game? What was not saved is lost.   OK: leave     Any other key: play on"); DrawNow(); return EKeyWasConsumed;
#endif
                } if (!b && c == EStdKeyIncVolume) { Volume(1); SaveCfg(); } if (!b && c == EStdKeyDecVolume) { Volume(-1); SaveCfg(); } if (!b && (c == EStdKeyYes || c == 'H')) { gHud = !gHud; gCfg.hud = gHud; SaveCfg(); } }
            else if (t == EEventKeyUp) KeyUp(c, b); return EKeyWasConsumed;
        }
    }
#ifdef E6
    /* Three ways to the screen, the first that needs at most 25 ms for a picture stays: 1 the graphics chip, 2 the window server enlarges a small bitmap, 0 a bitmap of 640 x 480 (36 ms on the E6) */
    template <class T> void Over(T *d, TInt p, TInt w, TInt h)                                                     /* volume and FPS in the small picture */
    {
        TBool b = iBig; TSize s = iSize; iBig = EFalse; iSize = TSize(w, h); Bar(d, p, (T)0x47e8, (T)0x4208); if (gHud) { Digits(d, p, 2, gFps, (T)0x07e0); Digits(d, p, 20, gMs, (T)0x07e0); } iBig = b; iSize = s;
    }
    void SetWay(TInt w)
    {
        iTried = 0; iTime = 0; if (w != 1) { delete iGl; iGl = 0; }
        if (w == 1 && !iGl) {
            gCfg.way = 11; SaveNow(); gUiStage = 12; iGl = new CGl; TInt e = iGl ? iGl->Open() : 1; gUs[1] = e; gUs[5] = iGl ? iGl->iErr : KErrNoMemory; if (e) { delete iGl; iGl = 0; gCfg.way = 13; SaveNow(); w = 2; }
        }
        iWay = w; if (!w && !iDsa) { TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion); iPics = 60; }
    }
    void Leave6() { delete iGl; iGl = 0; if (gCfg.way == 11) { gCfg.way = 10; SaveNow(); } }          /* left before the test was over: no verdict */
    void Settle(TInt w) { if (w != iWay) SetWay(w); iFixed = ETrue; gUs[4] = iWay == 1 ? 2 : iWay == 2 ? 3 : 1; gCfg.way = iWay == 1 ? 12 : 13; SaveNow(); }
    TBool Small()                                           /* false: way 0 has to show the picture */
    {
        TInt w = gPic.w, h = gPic.h; if (iWay < 0) { if (gCfg.way == 13) { SetWay(2); } else SetWay(1); } if (!iWay || w > CGl::KTexW || h > CGl::KTexH) return EFalse; u32 t = p_usui();
        if (iWay == 1) {
            gUiStage = 13; gt_show(iGl->iPix, w * 2, 16, w, h, gPic.px, w, h, gPic.st); Over(iGl->iPix, w, w, h); gShown.Signal(); u32 t1 = p_usui(); gUiStage = 14; iGl->Upload(w, h); u32 t2 = p_usui(); gUiStage = 15;
            if (!iGl->Show(w, h)) { gUs[1] = iGl->iStep; gUs[5] = iGl->iErr; delete iGl; iGl = 0; if (iLost++) Settle(2); else SetWay(1); return ETrue; } gPart[0] += t1 - t; gPart[1] += t2 - t1; gPart[2] += p_usui() - t2;          /* the chip was taken away: once more from the start, then without it */
        } else {
            if (!iSmall || iSmall->SizeInPixels() != TSize(w, h)) { delete iSmall; iSmall = new CFbsBitmap; if (!iSmall || iSmall->Create(TSize(w, h), EColor64K)) { delete iSmall; iSmall = 0; Settle(0); return EFalse; } }
            gUiStage = 16; iSmall->LockHeap(); TUint16 *d = (TUint16 *)iSmall->DataAddress(); TInt p = CFbsBitmap::ScanLineLength(w, EColor64K); gt_show(d, p, 16, w, h, gPic.px, w, h, gPic.st); Over(d, p / 2, w, h); iSmall->UnlockHeap(); gShown.Signal(); u32 t1 = p_usui();
            gUiStage = 17; DrawNow(); iCoeEnv->WsSession().Flush(); iCoeEnv->ScreenDevice()->DisplayMode();          /* a question to the window server: the answer comes after the drawing */
            gPart[0] += t1 - t; gPart[1] += p_usui() - t1;
        }
        if (!iFixed && ++iTried > 6) {
            iTime += p_usui() - t; if (iTried == 46) {
                TInt us = iTime / 40; gUs[iWay == 1 ? 3 : 2] = us; if (us <= 25000) Settle(iWay); else if (iWay == 1) SetWay(2); else if (gUs[3] && gUs[3] <= us && gUs[3] < 36000) Settle(1); else Settle(us < 36000 ? 2 : 0);
            }
        }
        return ETrue;
    }
#endif
    void ReadyL()
    {
        gUiStage = 1;
        if (gDone && !gMsg[0]) {                            /* the game was ended from its own menu. Leaving the application from inside an active object is what used to crash: close what is open and end the process */
            StopSound(); StopRumble();
#ifdef ANYGAME
            if (gOther) { gCfg.eng = GAME_ENGINE == 1 ? 2 : 1; iDirty = ETrue; }
#endif
            if (iDirty) SaveNow();
#ifdef E6
            Leave6();
#endif
            if (iDsa) iDsa->Cancel(); iCoeEnv->WsSession().Flush(); RProcess().Kill(KErrNone); return;
        }
        iReady->Arm();
#ifdef E6
        if (gMsg[0]) Leave6();
#endif
        if (gMsg[0]) { Message(); DrawNow(); return; }
#ifdef E6
        if (!gPause && Small()) gUiStage = 7; else
#endif
        if (!gPause) {
            /* Two kinds of bitmap for the window server to copy: 16 bit, or the display's own 32 bit pixels. Both are timed for a while on this phone, then the faster one stays. (The display's own memory is never touched: that froze phones when the Home key was pressed) */
            u32 t = p_usui(); RRegion *g = iDsaOn ? iDsa->DrawingRegion() : 0; TRect r(Place(), iSize); TBool whole = g && g->Count() == 1 && (*g)[0].Contains(r.iTl) && (*g)[0].Contains(r.iBr - TPoint(1, 1)), wide = whole && iBmp32 && (iPics < 60 ? iPics / 10 % 2 : gUs[4] == 3);
            if (wide) { gUiStage = 10; iBmp32->LockHeap(); Picture((u32 *)iBmp32->DataAddress(), CFbsBitmap::ScanLineLength(iSize.iWidth, EColor16MU), 32, (u32)0xff40ff40, (u32)0xff404040, (u32)0xff00ff00); iBmp32->UnlockHeap(); }
            else { gUiStage = 5; iBmp->LockHeap(); Picture((TUint16 *)iBmp->DataAddress(), CFbsBitmap::ScanLineLength(iSize.iWidth, EColor64K), 16, (TUint16)0x47e8, (TUint16)0x4208, (TUint16)0x07e0); iBmp->UnlockHeap(); }
            gShown.Signal(); gUiStage = 6; u32 t1 = p_usui(), t2 = t1; if (whole) { iDsa->Gc()->BitBlt(r.iTl, wide ? iBmp32 : iBmp); t2 = p_usui(); iDsa->ScreenDevice()->Update(); } else DrawNow(); u32 t3 = p_usui(); gPart[0] += t1 - t; gPart[1] += t2 - t1; gPart[2] += t3 - t2;
            if (whole && iPics < 60) { if (iPics % 10 > 1) iSum[iPics / 10 % 2] += p_usui() - t; if (++iPics == 60) { gUs[1] = iSum[0] / 24; gUs[3] = iSum[1] / 24; gUs[4] = iBmp32 && iSum[1] < iSum[0] ? 3 : 1; } }
            gUiStage = 7;
        } else { gShown.Signal(); gUiStage = 8; return; }
        if ((++iCount & 63) == 0) User::ResetInactivityTime(); gUiStage = 9;
    }
#ifdef E6
    void HandlePointerEventL(const TPointerEvent &e)
    {
        if (e.iType != TPointerEvent::EButton1Down) return; if (gMsg[0]) ExitL(); else if (g_popup) { TPoint q = e.iPosition - Place(); TInt s = iBig ? 2 : 1; if (q.iX >= 0 && q.iY >= 0 && q.iX < 320 * s && q.iY < 240 * s) g_touch = q.iY / s * 320 + q.iX / s; }
    }
#endif
private:
    template <class T> void Picture(T *d, TInt p, TInt bits, T on, T off, T c)
    {
        TInt z = iBig ? 2 : 1, w = p / sizeof(T); gt_show(d, p, bits, iSize.iWidth, iSize.iHeight, gPic.px, gPic.w, gPic.h, gPic.st); Bar(d, w, on, off); if (gHud) { Digits(d, w, 2 * z, gFps, c); Digits(d, w, 20 * z, gMs, c); }
    }
    TPoint Place() const { TSize s = Rect().Size(); return TPoint((s.iWidth - iSize.iWidth) / 2, (s.iHeight - iSize.iHeight) / 2); }
    /* The volume keys of the E72 and most other phones are no keys for a program: they come from the remote control server. A short press is a click, a long one press and release */
    void VolumeKeysL() { iFront = ETrue; iRep = CPeriodic::NewL(CActive::EPriorityStandard); iRem = CRemConInterfaceSelector::NewL(); CRemConCoreApiTarget::NewL(*iRem, *this); iRem->OpenTargetL(); }
    void MrccatoCommand(TRemConCoreApiOperationId o, TRemConCoreApiButtonAction a)
    {
        TInt d = o == ERemConCoreApiVolumeUp ? 1 : o == ERemConCoreApiVolumeDown ? -1 : 0; if (!d) return; gVolCmds++; TBool held = iRep->IsActive(); iRep->Cancel(); if (!iFront) return;
        if (a == ERemConCoreApiButtonPress) { iDir = d; iReps = 0; Volume(d); iRep->Start(400000, 150000, TCallBack(Again, this)); return; }
        if (a == ERemConCoreApiButtonClick && !held) Volume(d); SaveCfg();
    }
    static TInt Again(TAny *p) { CView *v = (CView *)p; v->Volume(v->iDir); if (++v->iReps >= 10) { v->iRep->Cancel(); v->SaveCfg(); } return 1; }
    /* no sound at all at 0 when the game starts; the stream is opened later when it is turned up */
    void Volume(TInt d) { gVol = Max(0, Min(100, gVol + d * 10)); gCfg.vol = gVol; if (gVol) gSound = 1; iVolT = p_usui(); iVolOn = ETrue; }
    template <class T> void Bar(T *d, TInt w, T on, T off)                                                           /* ten steps at the top for a moment after the volume was changed */
    {
        if (!iVolOn) return; if (p_usui() - iVolT > 1500000) { iVolOn = EFalse; return; }
        TInt z = iBig ? 2 : 1, x0 = iSize.iWidth / 2 - 51 * z; for (TInt y = 0; y < 12 * z; y++) for (TInt x = 0; x < 102 * z; x++) { TInt i = x / z - 1, k = i / 10; d[(y + 4 * z) * w + x0 + x] = i >= 0 && i < 100 && i % 10 > 0 && i % 10 < 9 && y >= 2 * z && y < 10 * z ? k < gVol / 10 ? on : off : (T)(sizeof(T) == 4 ? 0xff000000u : 0); }
    }
    void ExitL() { gQuit = 1; static_cast<CAknAppUi *>(iCoeEnv->AppUi())->ProcessCommandL(EEikCmdExit); }
    void Draw(const TRect &) const
    {
        CWindowGc &gc = SystemGc();
#ifdef E6
        if (iWay == 2 && iSmall && !gMsg[0]) { gc.DrawBitmap(Rect(), iSmall); return; }
#endif
        TRect r(Place(), iSize); if (r != Rect()) { gc.SetBrushColor(KRgbBlack); gc.SetBrushStyle(CGraphicsContext::ESolidBrush); gc.Clear(); } gc.BitBlt(r.iTl, iBmp);
    }
    template <class T> void Digits(T *d, TInt w, TInt x, TInt v, T c)                                                 /* small green number: pictures per second, milliseconds per step */
    {
        static const TUint16 f[10] = { 0x7b6f, 0x2492, 0x73e7, 0x79e7, 0x49ed, 0x79cf, 0x7bcf, 0x4927, 0x7bef, 0x79ef }; TInt z = iBig ? 2 : 1; if (v > 999) v = 999; if (v < 0) v = 0;
        TInt k[3] = { v / 100, v / 10 % 10, v % 10 }; for (TInt y = 0; y < 7 * z; y++) for (TInt i = 0; i < 14 * z; i++) d[(y + 2 * z) * w + x + i] = 0;
        for (TInt j = v > 99 ? 0 : 1; j < 3; j++) for (TInt y = 0; y < 5 * z; y++) for (TInt i = 0; i < 3 * z; i++) if (f[k[j]] >> (y / z * 3 + i / z) & 1) d[(y + 3 * z) * w + x + (1 + j * 4) * z + i] = c;
    }
    void CfgName(TDes &n) { n.Copy(_L("C:\\Data\\ps1kit\\")); TBuf<24> g; g.Copy(TPtrC8((const TUint8 *)GAME_NAME)); n.Append(g); n.Append(_L(".cfg")); }
    void LoadCfg()
    {
        TBuf<60> n; CfgName(n); RFile f; TInt i; Mem::FillZ(&gCfg, sizeof gCfg); gCfg.w = 320; gCfg.h = 240; gCfg.skip = 1; gCfg.vol = 80; gCfg.vib = 1;
        if (f.Open(iCoeEnv->FsSession(), n, EFileRead | EFileShareReadersOnly) == KErrNone) {
            KitCfg *c = (KitCfg *)User::AllocZ(sizeof(KitCfg)); if (c) { TPtr8 p((TUint8 *)c, 0, sizeof *c); if (!f.Read(p) && p.Length() >= 8 && c->magic == KIT_MAGIC && c->size == p.Length()) gCfg = *c; User::Free(c); } f.Close(); }
        gCfg.dir[KIT_PATH - 1] = gCfg.save[KIT_PATH - 1] = 0; for (i = 0; i < KIT_TRACKS; i++) gCfg.disc[i][KIT_PATH - 1] = 0;
#ifdef E6
        if (gCfg.way == 11) gCfg.way = 13; else if (gCfg.way != 12 && gCfg.way != 13) gCfg.way = 10; iWay = -1;        /* 11: the last game did not live to tell */
#endif
        gHud = gCfg.hud; if (gCfg.vol < 0 || gCfg.vol > 100) gCfg.vol = 80; gVol = gCfg.vol; gSound = gVol > 0;
    }
    void SaveCfg() { iDirty = ETrue; }                      /* written when the game is left: writing holds the picture up */
    void SaveNow() { iDirty = EFalse; if (gCfg.magic != KIT_MAGIC) return; TBuf<60> n; CfgName(n); RFile f; if (f.Replace(iCoeEnv->FsSession(), n, EFileWrite) == KErrNone) { f.Write(TPtrC8((const TUint8 *)&gCfg, sizeof gCfg)); f.Close(); } }
    static TInt Start(TAny *p) { TRAPD(e, ((CView *)p)->PlayL()); if (e) User::Panic(_L("PS1KIT"), e); return 0; }
    void PlayL()
    {
        iCoeEnv->WsSession().Flush();
#ifndef E6
        TRAPD(e, iDsa = CDirectScreenAccess::NewL(iCoeEnv->WsSession(), *iCoeEnv->ScreenDevice(), Window(), *this)); if (!e) Restart(RDirectScreenAccess::ETerminateRegion);
#endif
        gUiId = RThread().Id(); gUiT.Open(gUiId); User::LeaveIfError(gShown.CreateLocal(0)); User::LeaveIfError(gLock.CreateLocal()); User::LeaveIfError(gFileLock.CreateLocal()); iReady = new (ELeave) CReady(*this); iReady->Arm();
        g_direct = iSize.iWidth == 320 && iSize.iHeight == 240;
        TInt r = gGame.Create(_L("pmgame"), Game, 0x10000, NULL, NULL); if (r) { rt_fmt(gMsg, "The game thread could not be created (%d).", (int)r); Message(); DrawNow(); return; } gGame.SetPriority(EPriorityLess); iOn = ETrue; gGame.Resume();
        if (gSnd.Create(_L("pmsound"), SoundThread, 0x8000, 0x10000, 0x200000, NULL) == KErrNone) { gSndOn = 1; gSnd.SetPriority(EPriorityMore); gSnd.Resume(); }
        if (gCfg.vib && gVib.Create(_L("pmvibra"), RumbleThread, 0x4000, 0x4000, 0x40000, NULL) == KErrNone) { gVibOn = 1; gVib.Resume(); }
    }
    void AbortNow(RDirectScreenAccess::TTerminationReasons) { iDsaOn = EFalse; }
    void Restart(RDirectScreenAccess::TTerminationReasons) { if (!iDsa) return; TRAPD(e, iDsa->StartL()); iDsaOn = e == KErrNone; }
    void Text(const TDesC &s, const CFont *f, TRgb c, const TRect &r, CGraphicsContext::TTextAlign a) { iGc->UseFont(f); iGc->SetPenStyle(CGraphicsContext::ESolidPen); iGc->SetPenColor(c); iGc->SetBrushStyle(CGraphicsContext::ENullBrush); iGc->DrawText(s, r, (r.Height() + f->AscentInPixels() - f->DescentInPixels()) / 2, a, 0); iGc->DiscardFont(); }
    void Box(const TRect &r, TRgb c) { iGc->SetPenStyle(CGraphicsContext::ENullPen); iGc->SetBrushStyle(CGraphicsContext::ESolidBrush); iGc->SetBrushColor(c); iGc->DrawRect(r); }
    void Message() { Say(gMsg); }
    void Say(const char *s) { Box(TRect(iSize), KRgbBlack); TPtrC8 m((const TUint8 *)s); TBuf<60> t; TInt y = 60, i = 0; const CFont *f = AknLayoutUtils::FontFromId(EAknLogicalFontPrimarySmallFont); while (i < m.Length()) { TInt n = Min(36, m.Length() - i); if (i + n < m.Length()) { TInt k = n; while (k > 0 && m[i + k] != ' ') k--; if (k) n = k + 1; } t.Copy(m.Mid(i, n)); Text(t, f, KRgbWhite, TRect(10, y, iSize.iWidth - 10, y + 24), CGraphicsContext::ELeft); y += 24; i += n; } }
    void Loading()                                          /* the game's picture out of its .art, behind the icon of 40 x 40 with 3 bytes to a pixel */
    {
        TInt z = iBig ? 2 : 1, e = KErrNotFound; Box(TRect(iSize), KRgbBlack); RFile f; TBuf<60> n, g; g.Copy(TPtrC8((const TUint8 *)GAME_NAME)); for (TInt d = 0; e && d < 4; d++) { n.Format(_L("%c:\\resource\\ps1kit\\%S.art"), "cefg"[d], &g); e = f.Open(iCoeEnv->FsSession(), n, EFileRead | EFileShareReadersOnly); }
        if (!e) {
            CFbsBitmap *a = new CFbsBitmap; if (a && !a->Create(TSize(320, 240), EColor64K)) { HBufC8 *h = HBufC8::New(153600); if (h) { TPtr8 q(h->Des()); if (!f.Read(4800, q) && q.Length() == 153600) { a->LockHeap(); Mem::Copy(a->DataAddress(), q.Ptr(), 153600); a->UnlockHeap(); if (iBig) iGc->DrawBitmap(TRect(iSize), a); else iGc->BitBlt(TPoint(0, 0), a); } delete h; } } delete a; f.Close();
        }
        Text(_L("Loading..."), AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont), TRgb(255, 226, 120), TRect(152 * z, 110 * z, 314 * z, 150 * z), CGraphicsContext::ECenter);
    }
    CFbsBitmap *iBmp, *iBmp32; CAsyncCallBack *iStart;
#ifdef E6
    CGl *iGl; CFbsBitmap *iSmall; TInt iWay, iTried, iLost; u32 iTime, iAskT; TBool iFixed;
#endif
    CRemConInterfaceSelector *iRem; CPeriodic *iRep; enum { KHeld = 12 }; TInt iHeld, iHeldC[KHeld], iHeldB[KHeld]; u32 iHeldT[KHeld]; TInt iDir, iReps, iRaw; u32 iVolT; TBool iVolOn, iFront;
    TInt iPics; TUint32 iSum[2]; CFbsBitmapDevice *iDev; CFbsBitGc *iGc; CDirectScreenAccess *iDsa; CReady *iReady;  TSize iSize; TBool iBig, iOn, iDsaOn; TInt iCount; TBool iAsk, iDirty;
};

class CUi : public CAknAppUi
{
public:
    void ConstructL() { BaseConstructL(EAknEnableSkin); SetKeyBlockMode(ENoKeyBlock); /* else S60 swallows a key pressed while another is held: gas and steering */ SetOrientationL(EAppUiOrientationLandscape); iView = new (ELeave) CView; iView->ConstructL(); AddToStackL(iView); }
    ~CUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
    void HandleCommandL(TInt c) { if (c == EEikCmdExit || c == EAknSoftkeyExit) Exit(); }
    void HandleForegroundEventL(TBool f) { CAknAppUi::HandleForegroundEventL(f); if (iView) iView->Front(f); }
private: CView *iView;
};
class CDoc : public CAknDocument { public: CDoc(CEikApplication &a) : CAknDocument(a) {} CEikAppUi *CreateAppUiL() { return new (ELeave) CUi; } };
class CApp : public CAknApplication { TUid AppDllUid() const { return KUidPm; } CApaDocument *CreateDocumentL() { return new (ELeave) CDoc(*this); } };
static CApaApplication *NewApp() { return new CApp; }
TInt E32Main() { return EikStart::RunApplication(NewApp); }
