#pragma once

// Uses 60 Hz harness frame timestamps in microseconds since target startup.
enum { TH03_CLOCK_FRAME = 0, TH03_CLOCK_ORIGIN = 1 };

// Samples before each reference VSync. Program 0 is the native startup
// shell, 1 is OP, 2 is MAINL and 3 is MAIN on either backend. Input
// fields are the last sensed masks; original input scans can happen between
// edges and retain previous values.
#define TH03_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(program, U32)                                                            \
    X(count1, U32)                                                             \
    X(count2, U32)                                                             \
    X(single, U32)                                                             \
    X(p1_input, U32)                                                           \
    X(p2_input, U32)                                                           \
    X(seed, U32)                                                               \
    X(mode, U32)                                                               \
    X(p1_character, U32)                                                       \
    X(p2_character, U32)                                                       \
    X(rank, U32)                                                               \
    X(music, U32)                                                              \
    X(keys, U32)                                                               \
    X(battle_frame, U32)                                                       \
    X(result_frame, U32)                                                       \
    X(random_seed, U32)                                                        \
    X(random_ring_crc, U32)                                                    \
    X(random_cursor, U32)                                                      \
    X(stage, U32)                                                              \
    X(lives, U32)                                                              \
    X(credits, U32)                                                            \
    X(winner, U32)                                                             \
    X(round, U32)                                                              \
    X(p1_wins, U32)                                                            \
    X(p2_wins, U32)                                                            \
    X(p1_x, U32)                                                               \
    X(p1_y, U32)                                                               \
    X(p1_halfhearts, U32)                                                      \
    X(p1_gauge_charged, U32)                                                   \
    X(p1_gauge_available, U32)                                                 \
    X(p1_bombs, U32)                                                           \
    X(p1_hyper, U32)                                                           \
    X(p1_score, U32)                                                           \
    X(p2_x, U32)                                                               \
    X(p2_y, U32)                                                               \
    X(p2_halfhearts, U32)                                                      \
    X(p2_gauge_charged, U32)                                                   \
    X(p2_gauge_available, U32)                                                 \
    X(p2_bombs, U32)                                                           \
    X(p2_hyper, U32)                                                           \
    X(p2_score, U32)

#define TH03_FONT_PROFILE_SHINONOME 1
#define TH03_REFERENCE_PROFILE_HDI 4
#define TH03_REFERENCE_PROFILE_STAGED_SCORES 5
#define TH03_CHOICE_FIELDS(X) X(font_profile, U32) X(reference_profile, U32)
#define TH03_COLUMNS(X) TH03_CALC_FIELDS(X) TH03_CHOICE_FIELDS(X)

// Applies once after native startup, or after the original initializes
// its resident block and before its first sampled wait. Values keep the
// original byte widths except for the 32-bit seed.
#define TH03_START_FIELDS(X)                                                   \
    X(seed, U32)                                                               \
    X(mode, U32)                                                               \
    X(p1_character, U32)                                                       \
    X(p2_character, U32)                                                       \
    X(rank, U32)                                                               \
    X(music, U32)                                                              \
    X(keys, U32)
