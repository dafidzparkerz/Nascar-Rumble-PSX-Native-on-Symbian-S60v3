/* The translator (jit.c) and what it needs from the engine */
#ifndef JIT_H
#define JIT_H
#ifndef JIT_ABI
#define JIT_ABI 0                       /* 1: the game keeps to the calling rules of its compiler (temporary registers hold nothing across a call). Pepsiman does not in 800299d8, and it saves no measurable time */
#endif
#ifndef HWBASE
#include "game.h"
#endif
typedef void (*JitFn)(C *);
typedef struct { u32 a; JitFn f; int o; } HookEnt;
void jit_init(void); void jit_call(C *c, u32 a); void jit_changed(u32 a, u32 n); void jit_check(void); void jit_report(int all); u32 jit_session(void); extern int g_jitFuns, g_jitWords, g_jitMips, g_jitAgain;
/* rt.c */
JitFn jit_hook(u32 a);                  /* the engine's function for a console address, 0: the game's own */
int jit_isCode(u32 a); void jit_none(C *c); void jit_full(void); void BRK(u32 a);
/* gte.c */
void (*jit_gte(u32 op))(void); void jit_gteAny(u32 op);
/* the phone: memory for code, and making written code ready */
u32 *plat_code(int *size); void plat_imb(void *from, void *to);
#endif
