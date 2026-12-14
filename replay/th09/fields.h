#pragma once

// Lists the columns of a th09 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.
// Only the columns that the native port has so far.

// The p1_ and p2_ columns from stage_frames to eye_z are each side's
// stage and the eye of its camera, 0 while the side has no stage. The
// p1_ and p2_ columns from player_x to gauge are each side's player, 0
// while the side has none. The p1_ and p2_ bullet columns count each
// side's bullets in play and give the position of the first in slot
// order, 0 without any. The p1_ and p2_ enemy columns count each side's
// active enemies and place its first two, 0 for an enemy it lacks.
#define TH09_CALC_FIELDS(X)                                                    \
    X(p1_buttons, U32)                                                         \
    X(p2_buttons, U32)                                                         \
    X(shared_buttons, U32)                                                     \
    X(game_speed, F32)                                                         \
    X(stage, U32)                                                              \
    X(p1_stage_frames, U32)                                                    \
    X(p1_stage_time, I32)                                                      \
    X(p1_stage_index, I32)                                                     \
    X(p1_camera_x, F32)                                                        \
    X(p1_camera_y, F32)                                                        \
    X(p1_camera_z, F32)                                                        \
    X(p1_eye_x, F32)                                                           \
    X(p1_eye_y, F32)                                                           \
    X(p1_eye_z, F32)                                                           \
    X(p2_stage_frames, U32)                                                    \
    X(p2_stage_time, I32)                                                      \
    X(p2_stage_index, I32)                                                     \
    X(p2_camera_x, F32)                                                        \
    X(p2_camera_y, F32)                                                        \
    X(p2_camera_z, F32)                                                        \
    X(p2_eye_x, F32)                                                           \
    X(p2_eye_y, F32)                                                           \
    X(p2_eye_z, F32)                                                           \
    X(p1_player_x, F32)                                                        \
    X(p1_player_y, F32)                                                        \
    X(p1_player_state, U32)                                                    \
    X(p1_gauge, F32)                                                           \
    X(p2_player_x, F32)                                                        \
    X(p2_player_y, F32)                                                        \
    X(p2_player_state, U32)                                                    \
    X(p2_gauge, F32)                                                           \
    X(p1_bullets, U32)                                                         \
    X(p1_bullet_x, F32)                                                        \
    X(p1_bullet_y, F32)                                                        \
    X(p2_bullets, U32)                                                         \
    X(p2_bullet_x, F32)                                                        \
    X(p2_bullet_y, F32)                                                        \
    X(p1_enemy_count, U32)                                                     \
    X(p1_enemy0_x, F32)                                                        \
    X(p1_enemy0_y, F32)                                                        \
    X(p1_enemy1_x, F32)                                                        \
    X(p1_enemy1_y, F32)                                                        \
    X(p2_enemy_count, U32)                                                     \
    X(p2_enemy0_x, F32)                                                        \
    X(p2_enemy0_y, F32)                                                        \
    X(p2_enemy1_x, F32)                                                        \
    X(p2_enemy1_y, F32)

#define TH09_COLUMNS(X) TH09_CALC_FIELDS(X)
