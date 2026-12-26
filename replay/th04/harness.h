#pragma once

// Records the real OP, MAIN and MAINE lifetimes with original input polls
// and resident VSync cadence. Keeps original game files read-only.

#include "replay/harness/game.h"
#include "replay/th04/fields.h"

#define M_COLUMN(name, kind) TH04_COLUMN_##name,
enum { TH04_CALC_FIELDS(M_COLUMN) TH04_COLUMN_COUNT };
#undef M_COLUMN

#define TH04_BUTTONS(X)                                                        \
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
#define TH04_SAVES(X)                                                          \
    X("MIKO.CFG")                                                              \
    X("GENSOU.SCR")

#define TH04_CLOCK_FRAME 1
#define TH04_CLOCK_ORIGIN 2
#define TH04_CLOCK_SCANOUT 3

extern const HARNESS_GAME g_Th04Harness;
