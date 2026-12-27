#pragma once

// Lists the columns of a th095 case, in file order. X(name, kind) for each,
// where kind says how a column is printed: U32, I32, F32 (bits) or HASH.

// buttons is the word of the menus' input, as the calc reads it. screen,
// phase and cursor are the front end's screen, the phase of that screen and
// its cursor's entry, 0 once a scene runs; bgm_volume and se_volume the
// volumes in percent. frame counts the calcs from the first row, as the
// text layer counts them in the original. rng is the gameplay RNG and
// anm_rng the ANM's other one, each its seed and the count of values it
// generated.
// stage_frame counts the running scene's calcs from the end of its load and
// scene_timer is its countdown to the scene's end; aya_x and aya_y are
// Aya's position, aya_state her PLAYER_STATE, aya_aim her PLAYER_AIM and
// aya_timer the frames since her state began; camera_x, camera_y and camera_z
// the playfield's camera, which the stage's script moves. photo_state is
// the photo camera's PLAYER_CAMERA_STATE, photo_charge its charge, photo_taken
// the photos taken, photo_film those that scored, of photo_limit, and finder_x
// and finder_y its viewfinder. photo_score is the last photo's score and
// score the sum of the scoring photos' scores. enemy_count counts the active
// enemies, and enemy_x, enemy_y, enemy_time and enemy_sub are the first one's
// position and its main script context's time and subroutine, 0 without any.
// bullet_count counts the bullets in play at the last bullet calc, and
// bullet_x and bullet_y are the first one's position, by pool index.
// laser_count counts the lasers in the list, removed ones until they are
// freed, and laser_x, laser_y, laser_angle and laser_length are the first
// one's, in spawn order. All read 0 until the scene replaces the front
// end, after the select's fade.
#define TH095_CALC_FIELDS(X)                                                   \
    X(buttons, U32)                                                            \
    X(screen, I32)                                                             \
    X(phase, I32)                                                              \
    X(cursor, I32)                                                             \
    X(bgm_volume, I32)                                                         \
    X(se_volume, I32)                                                          \
    X(frame, I32)                                                              \
    X(game_speed, F32)                                                         \
    X(rng_seed, U32)                                                           \
    X(rng_generated, U32)                                                      \
    X(anm_rng_seed, U32)                                                       \
    X(anm_rng_generated, U32)                                                  \
    X(stage_frame, I32)                                                        \
    X(scene_timer, I32)                                                        \
    X(aya_x, F32)                                                              \
    X(aya_y, F32)                                                              \
    X(aya_state, I32)                                                          \
    X(aya_aim, I32)                                                            \
    X(aya_timer, I32)                                                          \
    X(camera_x, F32)                                                           \
    X(camera_y, F32)                                                           \
    X(camera_z, F32)                                                           \
    X(photo_state, I32)                                                        \
    X(photo_charge, F32)                                                       \
    X(photo_taken, I32)                                                        \
    X(photo_film, I32)                                                         \
    X(photo_score, I32)                                                        \
    X(score, I32)                                                              \
    X(photo_limit, I32)                                                        \
    X(finder_x, F32)                                                           \
    X(finder_y, F32)                                                           \
    X(enemy_count, U32)                                                        \
    X(enemy_x, F32)                                                            \
    X(enemy_y, F32)                                                            \
    X(enemy_time, I32)                                                         \
    X(enemy_sub, I32)                                                          \
    X(bullet_count, U32)                                                       \
    X(bullet_x, F32)                                                           \
    X(bullet_y, F32)                                                           \
    X(laser_count, U32)                                                        \
    X(laser_x, F32)                                                            \
    X(laser_y, F32)                                                            \
    X(laser_angle, F32)                                                        \
    X(laser_length, F32)

#define TH095_COLUMNS(X) TH095_CALC_FIELDS(X)
