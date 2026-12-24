#pragma once

// Lists the columns of a th10 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far.

// buttons is the word of the menus' input, as the calc reads it. rng is
// the gameplay RNG and effect_rng the effects' and ANM's, each its seed and
// the count of values it generated. scene is the original's main mode,
// screen, phase and cursor the title's (th10/menu.h), 0 without a title.
// hints, bgm_volume and se_volume are the option menu's settings. The
// game's columns, from stage to faith_decay, are 0 outside a game: frame
// is the stage's calc, score in tens, power in twentieths, faith in tens,
// faith_gauge the calcs left on its gauge and faith_decay its drain.
#define TH10_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(scene, I32)                                                              \
    X(screen, I32)                                                             \
    X(phase, I32)                                                              \
    X(cursor, I32)                                                             \
    X(character, I32)                                                          \
    X(shot_type, I32)                                                          \
    X(difficulty, I32)                                                         \
    X(hints, I32)                                                              \
    X(bgm_volume, I32)                                                         \
    X(se_volume, I32)                                                          \
    X(stage, I32)                                                              \
    X(frame, I32)                                                              \
    X(score, I32)                                                              \
    X(lives, I32)                                                              \
    X(power, I32)                                                              \
    X(continues, I32)                                                          \
    X(faith, I32)                                                              \
    X(faith_gauge, I32)                                                        \
    X(faith_decay, I32)                                                        \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(effect_rng_seed, U32)                                                    \
    X(effect_rng_generated, U32)

#define TH10_COLUMNS(X) TH10_CALC_FIELDS(X)

// The state that a case's [start] sets as the title starts, in place of
// the 0 that each RNG gets there otherwise: the seeds of the gameplay RNG
// and of the effects' and ANM's, which the original seeds from the clock
// at start-up. The menus draw no gameplay value, so rng_seed is also the
// seed that a run from the title starts stage 1 on. Each is 16-bit;
// higher bits are dropped. stage_states, from 1 to 25, names the replay
// slot replay/th10_NN.rpy, staged with the case, whose stage records a
// live run takes at each stage's first calc, as the original's playback
// puts them; 0, the default, takes none.
#define TH10_START_FIELDS(X)                                                   \
    X(rng_seed, U32)                                                           \
    X(effect_rng_seed, U32)                                                    \
    X(stage_states, U32)
