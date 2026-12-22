#pragma once

// Lists the columns of a th10 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far.

// buttons is the word of the menus' input, as the calc reads it. rng is
// the gameplay RNG and effect_rng the effects' and ANM's, each its seed and
// the count of values it generated.
#define TH10_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(effect_rng_seed, U32)                                                    \
    X(effect_rng_generated, U32)

#define TH10_COLUMNS(X) TH10_CALC_FIELDS(X)
