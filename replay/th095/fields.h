#pragma once

// Lists the columns of a th095 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.

// buttons is the word of the menus' input, as the calc reads it. screen,
// phase and cursor are the front end's screen, the phase of that screen and
// its cursor's entry; bgm_volume and se_volume the volumes in percent. frame
// counts the calcs from the first row, as the text layer counts them in the
// original. rng is the gameplay RNG and anm_rng the ANM's other one, each
// its seed and the count of values it generated.
#define TH095_CALC_FIELDS(X)                                                   \
    X(buttons, U32)                                                            \
    X(screen, I32)                                                             \
    X(phase, I32)                                                              \
    X(cursor, I32)                                                             \
    X(bgm_volume, I32)                                                         \
    X(se_volume, I32)                                                          \
    X(frame, I32)                                                              \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(anm_rng_seed, U32)                                                       \
    X(anm_rng_generated, U32)

#define TH095_COLUMNS(X) TH095_CALC_FIELDS(X)
