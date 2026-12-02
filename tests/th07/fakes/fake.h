#pragma once

// The state of the th07 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use. A hook, when set, runs inside the call it is named after.

#include "th07/enemy.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/replay.h"
#include "th07/scene.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 64

typedef struct {
    int32_t clear_count;
    int32_t clear_and_kept_lasers_count;
    int32_t clear_to_items_count;
    int32_t clear_with_bonus_count;
    int32_t clear_max_bonus;
    // What Bullet_ClearAllWithBonus and Bullet_Count return.
    int32_t bonus;
    int32_t count;
    int32_t stop_count;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_BULLET;

typedef struct {
    int32_t clamp_count;
    int32_t renew_count;
    int32_t release_orbits_count;
    int32_t clear_count;
    int32_t clear_max_bonus;
    int32_t clear_start;
    bool boss_active;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_ENEMY;

typedef struct {
    VEC3 pos;
    ITEM_TYPE type;
    ITEM_STATE state;
} FAKE_ITEM_SPAWN;

typedef struct {
    FAKE_ITEM_SPAWN spawns[FAKE_MAX_CALLS];
    int32_t spawn_count;
    int32_t reset_count;
    int32_t update_count;
    int32_t collect_all_count;
    int32_t drop_pulled_count;
    void (*on_update)(void);
    void (*on_draw)(void);
} FAKE_ITEM;

typedef struct {
    VEC3 pos;
    VEC3 size;
} FAKE_CONTACT;

typedef struct {
    VEC3 pos;
    VEC3 size;
    VEC3 origin;
    float angle;
    bool can_graze;
} FAKE_LASER_HIT;

typedef struct {
    // What Player_AngleFrom returns.
    float angle_from;
    int32_t angle_from_count;
    VEC3 angle_from_pos;
    // What Player_CheckHit and Player_CheckGraze return.
    PLAYER_CONTACT hit;
    PLAYER_CONTACT graze;
    FAKE_CONTACT hits[FAKE_MAX_CALLS];
    int32_t hit_count;
    FAKE_CONTACT grazes[FAKE_MAX_CALLS];
    int32_t graze_count;
    FAKE_LASER_HIT laser_hits[FAKE_MAX_CALLS];
    int32_t laser_hit_count;
    // Player_TouchesCollectBox records each box and touches those at x
    // touch_x.
    FAKE_CONTACT collect_boxes[ITEM_COUNT];
    int32_t collect_box_count;
    float touch_x;
    // What Player_CalcDamage returns.
    int32_t damage;
    bool hit_by_bomb;
    int32_t damage_count;
    // Player_CalcDamage returns what this returns, when set.
    int32_t (*on_calc_damage)(VEC3 pos, VEC3 size, bool *hit_by_bomb);
    int32_t border_starts;
    int32_t border_ends;
    PLAYER_CLEAR_AREA clear_areas[FAKE_MAX_CALLS];
    int32_t clear_area_count;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_PLAYER;

typedef struct {
    // The REPLAY_EVENT bits marked, and how many marks.
    uint32_t events;
    int32_t event_count;
    // What Replay_HasStage returns for each stage.
    bool has_stage[9];
    int32_t resave_count;
    RESULT (*on_register)(REPLAY_MODE mode, const char *path);
    void (*on_end_stage)(void);
} FAKE_REPLAY;

typedef struct {
    int32_t attempt_count;
    int32_t attempt_index;
    char attempt_name[64];
    int32_t capture_count;
    int32_t capture_index;
    int32_t capture_bonus;
    // What ResultScreen_GetSpellCardRecord answers.
    int32_t captures;
    int32_t attempts;
    void (*on_load_game_records)(void);
    void (*on_save_score)(void);
} FAKE_RESULT_RECORDS;

typedef struct {
    // What Scene_Get and Scene_GetRequested return.
    SCENE scene;
    SCENE requested;
    int32_t request_count;
    // The last scene requested; Scene_Request leaves requested as it is
    // unless follow_requests is set.
    SCENE last_request;
    bool follow_requests;
} FAKE_SCENE;

typedef enum {
    FAKE_FADE_IN,
    FAKE_SHAKE,
    FAKE_FADE_OUT,
    FAKE_FADE_OUT_SCREEN,
    FAKE_FLASH,
} FAKE_SCREEN_KIND;

typedef struct {
    FAKE_SCREEN_KIND kind;
    int32_t duration;
    // The shake's range, or the flash's count.
    int32_t from;
    int32_t to;
    int32_t count;
    uint32_t color;
} FAKE_SCREEN_CALL;

typedef struct {
    FAKE_SCREEN_CALL calls[FAKE_MAX_CALLS];
    int32_t call_count;
} FAKE_SCREEN_EFFECT;

typedef struct {
    uint32_t tint;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_STAGE;

typedef struct {
    int32_t run_adds;
    int32_t adds;
    int32_t restarts;
    int32_t stops;
} FAKE_PLAY_TIME;

extern FAKE_BULLET fake_Bullet;
extern FAKE_ENEMY fake_Enemy;
extern FAKE_ITEM fake_Item;
extern FAKE_PLAYER fake_Player;
extern FAKE_PLAY_TIME fake_PlayTime;
extern FAKE_REPLAY fake_Replay;
extern FAKE_RESULT_RECORDS fake_ResultRecords;
extern FAKE_SCENE fake_Scene;
extern FAKE_SCREEN_EFFECT fake_ScreenEffect;
extern FAKE_STAGE fake_Stage;
