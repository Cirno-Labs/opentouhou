#pragma once

// Records OP, MAIN and MAINE with original input polls and resident VSync
// cadence. Keeps original game files read-only.

#include "replay/harness/game.h"
#include "replay/th05/fields.h"

#define M_COLUMN(name, kind) TH05_COLUMN_##name,
enum { TH05_CALC_FIELDS(M_COLUMN) TH05_COLUMN_COUNT };
#undef M_COLUMN

#define TH05_BUTTONS(X)                                                        \
    X(up, 0x1u)                                                                \
    X(down, 0x2u)                                                              \
    X(left, 0x4u)                                                              \
    X(right, 0x8u)                                                             \
    X(up_left, 0x10u)                                                          \
    X(up_right, 0x20u)                                                         \
    X(down_left, 0x40u)                                                        \
    X(down_right, 0x80u)                                                       \
    X(shot, 0x100u)                                                            \
    X(space, 0x200u)                                                           \
    X(bomb, 0x400u)                                                            \
    X(cancel, 0x800u)                                                          \
    X(ok, 0x1000u)                                                             \
    X(q, 0x2000u)                                                              \
    X(focus, 0x4000u)

// Names the original's saves, upper-case 8.3, which every run, on either
// side, hides from the game unless its case stages them.
#define TH05_SAVES(X)                                                          \
    X("MIKO.CFG")                                                              \
    X("GENSOU.SCR")

#define TH05_CLOCK_FRAME 1
#define TH05_CLOCK_ORIGIN 2
#define TH05_CLOCK_SCANOUT 3

extern const HARNESS_GAME g_Th05Harness;
