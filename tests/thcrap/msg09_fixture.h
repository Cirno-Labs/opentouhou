#pragma once

// A weighted script and an absent script. Opcode 27 has opaque arguments;
// the two text boxes contain "a" and "b" in TH09's on-disk encoding.
// clang-format off
#define MSG09_FIXTURE_BYTES \
    2, 0, 0, 0, \
    20, 0, 0, 0, 0x80, 0, 0, 0, \
    0, 0, 0, 0, 0x12, 0, 0, 0, \
    0, 0, 27, 3, 0xaa, 0x11, 0x22, \
    10, 0, 16, 2, 0x16, 0x7e, \
    10, 0, 4, 4, 60, 0, 0, 0, \
    20, 0, 16, 2, 0x15, 0x7e, \
    20, 0, 4, 4, 60, 0, 0, 0, \
    20, 0, 0, 0,
// clang-format on
