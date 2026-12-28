/* The console's registers and memory for the translated code (tools/rec.py) */
#ifndef REC_H
#define REC_H
typedef unsigned u32; typedef int s32; typedef unsigned short u16; typedef short s16; typedef unsigned char u8;
#ifdef JIT_SPIN
typedef struct { u32 r[32], hi, lo; s32 spin; } C;                       /* spin: counted down where a loop may be waiting for something: jit.c */
#else
typedef struct { u32 r[32], hi, lo; } C;
#endif
typedef void (*Fn)(C *);
typedef struct { u32 a; Fn f; } FnEnt;
typedef struct { const char *n; u32 base; const FnEnt *t; const int *cnt; } OvlEnt;
typedef struct { int lba, ovl; } LbaEnt;                                /* the overlay whose first sector this is */
/* 2 MB at an address that is a multiple of 16 MB, so that the 24 bit links of drawing lists can be completed with its top byte */
#ifdef PHONE
extern u8 g_ram[];
#ifdef MASKALL                                                          /* every address is brought into the 2 MB, as the console does: address 0 can be used */
#define P(a) PM(a)
#else
#define P(a) (g_ram + ((a) - 0x80000000u))
#endif
#define PM(a) (g_ram + ((a) & 0x1fffff))
#else
extern u8 g_ram[]; u8 *memBad(u32 a, const char *f);
static inline u8 *P_(u32 a, const char *f) { u32 o = a & 0x7fffffffu; return o < 0x200000u ? g_ram + o : memBad(a, f); }
#define P(a) P_(a, __func__)
#define PM(a) (g_ram + ((a) & 0x1fffff))
#endif
typedef u32 __attribute__((may_alias)) w32; typedef u16 __attribute__((may_alias)) w16;
#define L8(a) ((u32)*(u8 *)P(a))
#define L8S(a) (*(signed char *)P(a))
#define L16(a) ((u32)*(w16 *)P(a))
#define L16S(a) (*(s16 __attribute__((may_alias)) *)P(a))
#define L32(a) (*(w32 *)P(a))
#define S8(a, v) (*(u8 *)P(a) = (u8)(v))
#define S16(a, v) (*(w16 *)P(a) = (u16)(v))
#define S32(a, v) (*(w32 *)P(a) = (v))
/* the same at register + number, 0 <= number or from the stack: it stays inside the 2 MB */
#if defined(PHONE) && defined(MASKALL)
#define PO(a, n) (PM(a) + (n))
#else
#define PO(a, n) P((a) + (n))
#endif
/* branches: hardly ever / nearly always taken; counted */
#define UN(c) __builtin_expect(!!(c), 0)
#define LK(c) __builtin_expect(!!(c), 1)
extern unsigned g_bc[][2];
#define BC(i, c) ({ int c_ = !!(c); g_bc[i][c_]++; c_; })
#define L8_(a, n) ((u32)*(u8 *)PO(a, n))
#define L8S_(a, n) (*(signed char *)PO(a, n))
#define L16_(a, n) ((u32)*(w16 *)PO(a, n))
#define L16S_(a, n) (*(s16 __attribute__((may_alias)) *)PO(a, n))
#define L32_(a, n) (*(w32 *)PO(a, n))
#define S8_(a, n, v) (*(u8 *)PO(a, n) = (u8)(v))
#define S16_(a, n, v) (*(w16 *)PO(a, n) = (u16)(v))
#define S32_(a, n, v) (*(w32 *)PO(a, n) = (v))
#define AL static inline __attribute__((always_inline, unused))
AL u32 LWL(u32 p, u32 r) { u32 a = p & 3, w = L32(p & ~3u); return a == 3 ? w : (r & (0xffffffu >> 8 * a)) | w << (24 - 8 * a); }
AL u32 LWR(u32 p, u32 r) { u32 a = p & 3, w = L32(p & ~3u); return !a ? w : (r & ~(~0u >> 8 * a)) | w >> 8 * a; }
AL void SWL(u32 p, u32 r) { u32 a = p & 3, q = p & ~3u; S32(q, a == 3 ? r : (L32(q) & (~0u << 8 * (a + 1))) | r >> (24 - 8 * a)); }
AL void SWR(u32 p, u32 r) { u32 a = p & 3, q = p & ~3u; S32(q, !a ? r : (L32(q) & ((1u << 8 * a) - 1)) | r << 8 * a); }
#define MULT(a, b) { long long q_ = (long long)(s32)(a) * (s32)(b); c->lo = (u32)q_; c->hi = (u32)(q_ >> 32); }
#define MULTU(a, b) { unsigned long long q_ = (unsigned long long)(a) * (b); c->lo = (u32)q_; c->hi = (u32)(q_ >> 32); }
AL void rdiv(C *c, s32 a, s32 b) { if (!b) { c->lo = a < 0 ? 1 : ~0u; c->hi = a; } else if (b == -1) { c->lo = 0u - (u32)a; c->hi = 0; } else { s32 q = a / b; c->lo = q; c->hi = a - q * b; } }
AL void rdivu(C *c, u32 a, u32 b) { if (!b) { c->lo = ~0u; c->hi = a; } else { u32 q = a / b; c->lo = q; c->hi = a - q * b; } }
/* the same with hi and lo in local variables (tools/rec.py: localize) */
#define MULT_(a, b) { long long q_ = (long long)(s32)(a) * (s32)(b); lo = (u32)q_; hi = (u32)(q_ >> 32); }
#define MULTU_(a, b) { unsigned long long q_ = (unsigned long long)(a) * (b); lo = (u32)q_; hi = (u32)(q_ >> 32); }
#define DIV_(a, b) { s32 a_ = (a), b_ = (b); if (!b_) { lo = a_ < 0 ? 1 : ~0u; hi = a_; } else if (b_ == -1) { lo = 0u - (u32)a_; hi = 0; } else { s32 q_ = a_ / b_; lo = q_; hi = a_ - q_ * b_; } }
#define DIVU_(a, b) { u32 a_ = (a), b_ = (b); if (!b_) { lo = ~0u; hi = a_; } else { u32 q_ = a_ / b_; lo = q_; hi = a_ - q_ * b_; } }
#define DIV(a, b) rdiv(c, a, b)
#define DIVU(a, b) rdivu(c, a, b)
void DYN(C *c, u32 a); void BRK(u32 a); void hle_wait(void), hle_poll(void);
/* loops that only look at memory until an interrupt changes it (tools/rec.py: waits) */
#define SPIN() hle_wait()
#define SPINP() hle_poll()
#include "gte.h"
#define GTE_D29(v) ((void)(v))
#define GTE_D31(v) ((void)(v))
#endif
