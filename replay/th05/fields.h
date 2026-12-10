#pragma once

// Represents an unset setup rank as Normal. OP's columns only: MAIN's
// gameplay columns come with MAIN.
#define TH05_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(program, U32)                                                            \
    X(count1, U32)                                                             \
    X(count2, U32)                                                             \
    X(actions, U32)                                                            \
    X(focus, U32)                                                              \
    X(menu_seed, U32)                                                          \
    X(random_seed, U32)                                                        \
    X(random_ring_crc, U32)                                                    \
    X(random_cursor, U32)                                                      \
    X(rank, U32)                                                               \
    X(lives, U32)                                                              \
    X(bombs, U32)                                                              \
    X(music, U32)                                                              \
    X(effects, U32)                                                            \
    X(turbo, U32)                                                              \
    X(character, U32)                                                          \
    X(demo, U32)                                                               \
    X(logo_shown, U32)                                                         \
    X(score0, U32)                                                             \
    X(score1, U32)                                                             \
    X(score2, U32)                                                             \
    X(score3, U32)                                                             \
    X(score4, U32)                                                             \
    X(score5, U32)                                                             \
    X(score6, U32)                                                             \
    X(score7, U32)

#define TH05_COLUMNS_VERSION 1
