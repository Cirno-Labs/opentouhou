#pragma once

// The implemented foundation state, in its stable recording order.
#define TH11_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(effect_rng_seed, U32)                                                    \
    X(effect_rng_generated, U32)
#define TH11_COLUMNS(X) TH11_CALC_FIELDS(X)

#define TH11_START_FIELDS(X)                                                   \
    X(rng_seed, U32)                                                           \
    X(effect_rng_seed, U32)
