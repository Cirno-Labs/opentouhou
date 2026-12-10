#pragma once

// Represents an unset setup rank as Normal. The columns from
// gameplay_active on are MAIN's and zero outside it; run_lives and
// run_bombs are the stage's counts, not the configured ones.
#define TH05_CALC_FIELDS(X)                                                    \
    X(buttons, U32)                                                            \
    X(program, U32)                                                            \
    X(count1, U32)                                                             \
    X(count2, U32)                                                             \
    X(actions, U32)                                                            \
    X(focus, U32)                                                              \
    X(menu_seed, U32)                                                          \
    X(random_seed, U32)                                                        \
    X(random_ring_crc, U32)                                                    \
    X(random_cursor, U32)                                                      \
    X(rank, U32)                                                               \
    X(lives, U32)                                                              \
    X(bombs, U32)                                                              \
    X(music, U32)                                                              \
    X(effects, U32)                                                            \
    X(turbo, U32)                                                              \
    X(character, U32)                                                          \
    X(demo, U32)                                                               \
    X(logo_shown, U32)                                                         \
    X(stage, U32)                                                              \
    X(end_sequence, U32)                                                       \
    X(misses, U32)                                                             \
    X(bombs_used, U32)                                                         \
    X(gameplay_active, U32)                                                    \
    X(frame, U32)                                                              \
    X(std_frames, U32)                                                         \
    X(total_frames, U32)                                                       \
    X(slow_frames, U32)                                                        \
    X(gameplay_rank, U32)                                                      \
    X(slowdown, U32)                                                           \
    X(scroll_active, U32)                                                      \
    X(player_x, U32)                                                           \
    X(player_y, U32)                                                           \
    X(hit, U32)                                                                \
    X(miss_time, U32)                                                          \
    X(invincibility, U32)                                                      \
    X(power, U32)                                                              \
    X(shot_level, U32)                                                         \
    X(dream, U32)                                                              \
    X(run_lives, U32)                                                          \
    X(run_bombs, U32)                                                          \
    X(graze, U32)                                                              \
    X(boss_phase, U32)                                                         \
    X(midboss_active, U32)                                                     \
    X(bomb_active, U32)                                                        \
    X(score0, U32)                                                             \
    X(score1, U32)                                                             \
    X(score2, U32)                                                             \
    X(score3, U32)                                                             \
    X(score4, U32)                                                             \
    X(score5, U32)                                                             \
    X(score6, U32)                                                             \
    X(score7, U32)

#define TH05_COLUMNS_VERSION 3
