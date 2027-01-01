#pragma once

// Lists the columns of a th11 case, in file order. X(name, kind) for each,
// where kind says how a column is printed. Only the columns that the
// native port has so far.

// The game's columns, from stage to graze, are 0 outside a game.
//
// buttons: the physical input word, as the calc reads it.
//
// frame: the stage's calc.
//
// score: in tens.
//
// fragments: the pieces of the next life.
//
// point: the point value, in hundredths.
//
// gauge: 10000 when full.
//
// rng_seed, rng_generated: the gameplay RNG's seed and the count of values
// it generated.
//
// effect_rng_seed, effect_rng_generated: the same for the RNG of the
// scenes and effects.
#define TH11_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(stage, I32)                                                              \
    X(frame, I32)                                                              \
    X(score, I32)                                                              \
    X(lives, I32)                                                              \
    X(power, I32)                                                              \
    X(fragments, I32)                                                          \
    X(point, I32)                                                              \
    X(gauge, I32)                                                              \
    X(graze, I32)                                                              \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(effect_rng_seed, U32)                                                    \
    X(effect_rng_generated, U32)
#define TH11_COLUMNS(X) TH11_CALC_FIELDS(X)

// The seeds that a case's [start] sets as the title starts.
//
// stage_states, from 1 to 25, names the replay slot replay/th11_NN.rpy,
// staged with the case, whose stage records a live run takes at each
// stage's first calc, as the original's playback puts them; 0, the
// default, takes none.
//
// continues: the count of continues that a live run holds from each
// stage's first calc on, which picks the ending; 0, the default, leaves
// the run's own count.
#define TH11_START_FIELDS(X)                                                   \
    X(rng_seed, U32)                                                           \
    X(effect_rng_seed, U32)                                                    \
    X(stage_states, U32)                                                       \
    X(continues, U32)
