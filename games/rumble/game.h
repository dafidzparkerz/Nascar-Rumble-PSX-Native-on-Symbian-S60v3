/* NASCAR Rumble: what differs from the engine's usual ways. Values not given here: engine/src/defaults.h */
#ifndef GAME_H
#define GAME_H
#define HWBASE 0x4000
#define CDX                             /* the drive with its callbacks: engine/any/cdx.c */
#define GAME_VSYNC
#define GAME_DRAW
#define GAME_EVENTS                     /* the card by the system's calls and events */
#define GAME_MDEC                       /* films: the game's own player, only the chip is ours */
#define GAME_POLL
#define GPU_QUIET 20                    /* it always says when a picture is ready */
#define XFER_LATER
#include "defaults.h"
#endif
