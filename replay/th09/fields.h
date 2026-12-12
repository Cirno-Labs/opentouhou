#pragma once

// Lists the columns of a th09 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far.

#define TH09_CALC_FIELDS(X)                                                    \
    X(p1_buttons, U32)                                                         \
    X(p2_buttons, U32)                                                         \
    X(shared_buttons, U32)                                                     \
    X(game_speed, F32)

#define TH09_COLUMNS(X) TH09_CALC_FIELDS(X)
