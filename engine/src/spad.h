/* The sound chip's registers lie in the console's memory (see tools/rec.py) */
#ifndef SPAD_H
#define SPAD_H
#include "game.h"
extern unsigned char g_ram[];
#define g_spureg ((unsigned short __attribute__((may_alias)) *)(g_ram + (HWBASE + 0x1c00)))
void hle_log(const char *f, ...); void hle_poll(void); void hle_wait(void);
#endif
