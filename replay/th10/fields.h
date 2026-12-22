#pragma once

// Lists the columns of a th10 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far.

// buttons is the word of the menus' input, as the calc reads it.
#define TH10_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(game_speed, F32)

#define TH10_COLUMNS(X) TH10_CALC_FIELDS(X)
