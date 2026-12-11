#pragma once

// Lists the columns of a th08 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far; the rest of the
// original's traced state follows as the port grows.

#define TH08_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)

#define TH08_COLUMNS(X) TH08_CALC_FIELDS(X)
