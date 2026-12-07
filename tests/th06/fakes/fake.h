#pragma once

// The state of the th06 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th06/bomb.h"
#include "th06/bullet_pool.h"
#include "th06/effect_pool.h"
#include "th06/enemy.h"
#include "th06/gui.h"
#include "th06/item_pool.h"
#include "th06/player.h"
#include "th06/scene.h"
#include "th06/scenes/gameplay.h"
#include "th06/stage.h"

#include "core/math/vec.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 64

typedef struct {
    int32_t slot;
    const char *path;
    int32_t first_sprite;
} FAKE_ANM_LOAD;

typedef struct {
    FAKE_ANM_LOAD loads[FAKE_MAX_CALLS];
    int32_t load_count;
    int32_t releases[FAKE_MAX_CALLS];
    int32_t release_count;
    // Anm_Load fails for this slot.
    int32_t fail_slot;
    uint32_t generation;
} FAKE_ANM;

typedef struct {
    // Shown as g_Bomb. Bomb_Start sets running and Bomb_Reset clears it.
    BOMB state;
    // What Bomb_Start and Bomb_Update return. Bomb_Reset sets it to keep
    // the speed scale at 1.
    BOMB_RESULT result;
    int32_t reset_count;
    int32_t start_count;
    int32_t update_count;
    int32_t clear_count;
    // The clear_count at the last Bomb_Start or Bomb_Update.
    int32_t clear_count_at_update;
    // What Bomb_DamageEnemy returns, and the last box it was given.
    int32_t damage;
    int32_t hits;
    VEC3 damage_min;
    VEC3 damage_max;
} FAKE_BOMB;

typedef struct {
    BULLET_SHOOTER fired[FAKE_MAX_CALLS];
    int32_t fire_count;
    BULLET_SHOOTER laser_shots[FAKE_MAX_CALLS];
    LASER lasers[FAKE_MAX_CALLS];
    int32_t laser_count;
    int32_t clear_count;
    int32_t clear_to_items_count;
    int32_t clear_with_bonus_count;
    int32_t clear_max_bonus;
    bool clear_to_items;
    int32_t freeze_count;
    int32_t freeze_mode;
    int32_t send_off_count;
    int32_t send_off_max;
    float send_off_range;
    float send_off_offset;
    int32_t swirl_count;
    VEC3 swirl_center;
    float swirl_base;
    int32_t scatter_count;
    int32_t burst_count;
    VEC3 burst_center;
    // What BulletPool_BurstAroundLarge returns.
    int32_t burst_large;
} FAKE_BULLET;

typedef struct {
    EFFECT_TYPE type;
    VEC3 pos;
    int32_t count;
    uint32_t color;
} FAKE_EFFECT_SPAWN;

typedef struct {
    FAKE_EFFECT_SPAWN spawns[FAKE_MAX_CALLS];
    // The effect each spawn returns.
    EFFECT effects[FAKE_MAX_CALLS];
    int32_t spawn_count;
} FAKE_EFFECT;

typedef struct {
    int32_t sub;
    VEC3 pos;
    int16_t life;
    int16_t item;
    int32_t score;
} FAKE_ENEMY_SPAWN;

typedef struct {
    FAKE_ENEMY_SPAWN spawn;
    int32_t spawn_count;
    // The enemy each spawn returns.
    ENEMY enemy;
    int32_t renew_count;
    int32_t clamp_count;
    int32_t release_orbits_count;
    int32_t kill_all_count;
} FAKE_ENEMY;

typedef struct {
    int32_t register_count;
    bool register_next_stage;
    int32_t remove_count;
    bool remove_next_stage;
    // The begin of g_SceneGameplay returns what this returns, when set.
    RESULT (*on_register)(void);
    SCENE_EVENT_START_ARGS start; // the payload of the last begin that had one
} FAKE_GAMEPLAY;

typedef struct {
    bool msg_running;
    bool msg_holds_timeline;
    bool msg_skippable;
    int32_t msg_started;
    int32_t bomb_name_sprite;
    const char *bomb_name;
    int32_t bomb_name_ends;
    int32_t spell_name_count;
    int32_t spell_name_sprite;
    char spell_name[64];
    int32_t spell_name_ends;
    int32_t spell_bonus_count;
    int32_t spell_bonus;
    int32_t bonus_popup_count;
    int32_t bonus_popup;
    int32_t full_power_popup_count;
    GUI_RESULT result; // what Gui_Update returns
} FAKE_GUI;

typedef struct {
    VEC3 pos;
    ITEM_TYPE type;
    ITEM_STATE state;
} FAKE_ITEM_SPAWN;

typedef struct {
    FAKE_ITEM_SPAWN spawns[FAKE_MAX_CALLS];
    int32_t spawn_count;
    int32_t collect_all_count;
    int32_t death_drop_count;
    VEC3 death_drop_pos;
    bool death_drop_last_life;
} FAKE_ITEM;

typedef struct {
    VEC3 pos;
    VEC3 size;
    VEC3 origin;
    float angle;
    bool can_graze;
} FAKE_LASER_HIT;

typedef struct {
    // What Player_GetAngleFrom and Player_GetAngleTo return.
    float angle_from;
    float angle_to;
    int32_t angle_from_count;
    VEC3 angle_from_pos;
    // What Player_CheckGraze and Player_CheckHit return.
    PLAYER_CONTACT graze;
    PLAYER_CONTACT hit;
    int32_t graze_count;
    int32_t hit_count;
    VEC3 hit_size;
    FAKE_LASER_HIT laser_hits[FAKE_MAX_CALLS];
    int32_t laser_hit_count;
    // Player_TouchesGrazeBox records each box and touches those at x
    // touch_x.
    VEC3 graze_box_pos[ITEM_COUNT];
    VEC3 graze_box_size[ITEM_COUNT];
    int32_t graze_box_count;
    float touch_x;
    // What Player_CalcDamage returns.
    int32_t damage;
    bool hit_by_bomb;
    int32_t damage_count;
    // What Player_IsBombing returns.
    bool bombing;
} FAKE_PLAYER;

typedef struct {
    int32_t duration;
    int32_t from;
    int32_t to;
} FAKE_SHAKE;

typedef struct {
    FAKE_SHAKE shakes[FAKE_MAX_CALLS];
    int32_t shake_count;
} FAKE_SCREEN_EFFECT;

typedef struct {
    // Shown as g_Stage.
    STAGE state;
} FAKE_STAGE;

extern FAKE_ANM fake_Anm;
extern FAKE_BOMB fake_Bomb;
extern FAKE_BULLET fake_Bullet;
// The bullets behind g_BulletPool, which tests fill.
extern BULLET_POOL fake_Bullets;
extern FAKE_EFFECT fake_Effect;
extern FAKE_ENEMY fake_Enemy;
// What g_EnemyPool shows.
extern ENEMY_POOL fake_Enemies;
extern FAKE_GAMEPLAY fake_Gameplay;
extern FAKE_GUI fake_Gui;
// What g_Gui shows.
extern GUI fake_GuiState;
// What g_Player shows.
extern PLAYER fake_PlayerState;
extern FAKE_ITEM fake_Item;
extern FAKE_PLAYER fake_Player;
extern FAKE_SCREEN_EFFECT fake_ScreenEffect;
extern FAKE_STAGE fake_Stage;
