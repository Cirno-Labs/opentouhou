#pragma once

// Compares controlled OP input and IRAND calls, not natural OP scene flow.
// The original profile runs the attested OP from a read-only HDI with RAM
// copy-on-write. Its unpacked main entry is replaced only in guest memory
// by an authored loop calling original VSYNC_START, frame_delay(1), input
// reset/sense and IRAND. Original counter waits admit one invocation per
// physical edge. The native profile runs the same primitives on its own
// wait clock, without starting the production game scenes.
// Shift is supplied in BIOS modifier state at 053Ah before the original
// input call; it is separate from the key bitmap. Keyboard firmware and
// typematic delivery are not part of this controlled input profile.
//
// Both use phase zero, first physical edge on host tick two. A row describes
// the preceding completed calls; the first row holds the initialized latch
// and probe result zero. Return values are preserved in probe-owned storage.
// This profile establishes neither resident handoffs, natural startup,
// gameplay, graphics nor CPU/IRQ latency. Screenshots are not comparable.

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

extern const HARNESS_GAME g_Th04Harness;
