#pragma once

// Lists the columns of a th11 case, in file order. X(name, kind) for each,
// where kind says how a column is printed. Only the columns that the
// native port has so far.
#define TH11_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(effect_rng_seed, U32)                                                    \
    X(effect_rng_generated, U32)
#define TH11_COLUMNS(X) TH11_CALC_FIELDS(X)

// The seeds that a case's [start] sets as the title starts.
#define TH11_START_FIELDS(X)                                                   \
    X(rng_seed, U32)                                                           \
    X(effect_rng_seed, U32)
