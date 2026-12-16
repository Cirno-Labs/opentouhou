#pragma once

// The state of the th08 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th08/bomb.h"
#include "th08/bullet_pool.h"
#include "th08/effect_pool.h"
#include "th08/enemy.h"
#include "th08/enemy/ecl/vm.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/screen_effect.h"
#include "th08/spell_card.h"
#include "th08/stage.h"

#include "core/base/result.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 64

typedef struct {
    bool msg_running;
    bool msg_holds_timeline;
    bool msg_skippable;
    bool loading_shown;
    int32_t msg_started;
    int32_t loading_bar_starts;
    const GUI_PRACTICE_SONG *practice_song; // what Gui_GetPracticeSong returns
    int32_t spell_bonus_count;
    int32_t spell_bonus;
    int32_t bonus_popup_count;
    int32_t bonus_popup;
    int32_t full_power_popup_count;
    int32_t spell_failed_popup_count;
    bool spell_failed_last;
    int32_t clock_starts;
    int32_t clock_advances;
    int32_t clock_ends;
    int32_t clock_hides;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
    GUI_RESULT result; // what Gui_Update returns
    CHAIN_STATUS (*calc)(void *arg); // what Gui_Register was given
} FAKE_GUI;

typedef struct {
    STAGE state; // what g_Stage shows
    uint32_t tint;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_STAGE;

typedef struct {
    int32_t clear_count;
    int32_t clear_to_items_count;
    int32_t clear_with_bonus_count;
    int32_t clear_max_bonus;
    int32_t clear_circle_count;
    // What BulletPool_ClearAllWithBonus and BulletPool_Count return.
    int32_t bonus;
    int32_t count;
    int32_t fire_count;
    BULLET_SHOOTER fired; // the last BulletPool_FirePattern
    // The last calls of the ECL pattern helpers, and how often each ran.
    const BULLET_ZONES *bounce_zones;
    int32_t bounce_count;
    uint32_t toggle_mask;
    float toggle_angle;
    float toggle_speed;
    int32_t toggle_count;
    uint32_t cycle_mask;
    float cycle_speed;
    int32_t cycle_count;
    int32_t slow_down_count;
    int32_t end_slow_down_count;
} FAKE_BULLET;

typedef struct {
    VEC3 pos;
    ITEM_TYPE type;
    ITEM_STATE state;
} FAKE_ITEM_SPAWN;

typedef struct {
    FAKE_ITEM_SPAWN spawns[FAKE_MAX_CALLS];
    int32_t spawn_count;
    int32_t reset_count;
    int32_t collect_all_count;
    int32_t recycle_count;
    // The next ItemPool_Update calls that ask for a clear.
    int32_t clears_to_ask;
    int32_t gauge_hold; // the last ItemPool_HoldGauge
} FAKE_ITEM;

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
    // EffectPool_SpawnReserved starts reserved[slot] with a fresh script and
    // records its type.
    EFFECT reserved[EFFECT_RESERVED_COUNT];
    EFFECT_TYPE reserved_types[EFFECT_RESERVED_COUNT];
} FAKE_EFFECT;

typedef struct {
    BOMB state; // what g_Bomb shows
    BOMB_RESULT result; // what Bomb_Start and Bomb_Update return
    int32_t reset_count;
    int32_t start_count;
    int32_t update_count;
    int32_t draw_count;
    int32_t ring_count; // Bomb_StartFadingRing calls
    // Stops the bomb in the Bomb_Update call that makes update_count reach
    // it, when above 0.
    int32_t stop_at;
} FAKE_BOMB;

// Counts the bonus clears of the enemies, and records the last spawn
// with variables.
typedef struct {
    int32_t clear_count;
    int32_t clear_max_bonus;
    int32_t spawn_count;
    int32_t spawn_sub;
    VEC3 spawn_pos;
    int32_t spawn_life;
    ECL_VARS spawn_vars;
} FAKE_ENEMY;

// Records the subroutines started on enemy states and the runs.
typedef struct {
    int16_t starts[FAKE_MAX_CALLS];
    int32_t start_count;
    int32_t run_count;
    // EnemyEcl_RunEnemy returns what this returns, when set.
    ECL_RUN (*on_run)(ENEMY *enemy);
} FAKE_ECL;

// Records the last flash and ramped shake of the screen effects, and the
// frames of the last ScreenEffect_StopFor, which ScreenEffect_CountFrame
// counts down.
typedef struct {
    int32_t flash_count;
    int32_t flash_duration;
    int32_t flash_flashes;
    uint32_t flash_color;
    int32_t shake_ramp_count;
    int32_t shake_ramp[4]; // amplitude, rise, hold, fall
    int32_t stop_frames;
} FAKE_SCREEN_EFFECT;

typedef struct {
    SPELL_CARD state; // what g_SpellCard shows
    int32_t start_count;
    int32_t name_only_count;
    int32_t end_count;
    int32_t abort_count;
    int32_t end_name_count;
    int32_t bomb_name_count;
    // The face, the name and the sprite of the last SpellCard_ShowBombName.
    int32_t bomb_name_face;
    const char *bomb_name;
    int32_t bomb_name_sprite;
    int32_t end_bomb_name_count;
    int32_t bonus_added; // the sum of the SpellCard_AddBonus amounts
    int32_t time_out_count;
    int32_t lose_capture_count;
    int32_t lose_to_bomb_count;
    int32_t keep_bonus_count;
    VEC3 effect_pos; // the last SpellCard_SetEffectPos
} FAKE_SPELL_CARD;

extern FAKE_SCREEN_EFFECT fake_ScreenEffect;
extern FAKE_SPELL_CARD fake_SpellCard;
extern FAKE_BOMB fake_Bomb;
extern FAKE_ENEMY fake_Enemy;
extern FAKE_ECL fake_Ecl;
// What g_EnemyPool shows.
extern ENEMY_POOL fake_EnemyPoolState;
extern FAKE_BULLET fake_Bullet;
// What g_BulletPool shows; Bullet_ClearFlags clears flags there.
extern BULLET_POOL fake_BulletPoolState;
extern FAKE_EFFECT fake_Effect;
extern FAKE_GUI fake_Gui;
extern FAKE_ITEM fake_Item;
// What g_Gui shows.
extern GUI fake_GuiState;
// Holds what the tests of the player answer.
typedef struct {
    PLAYER_CONTACT graze; // Player_CheckGraze
    PLAYER_CONTACT hit; // Player_CheckHit
    PLAYER_CONTACT area; // Player_CheckHitAreas
    bool collects; // Player_TouchesCollectBox
    int32_t graze_count;
    int32_t hit_count;
    // Count the areas started; each takes the next entry of its array in
    // fake_PlayerState, wrapping at the end.
    int32_t hit_area_count;
    int32_t bomb_hitbox_count;
    PLAYER_CONTACT hit_ignoring_areas; // Player_CheckHitIgnoringAreas
    // What Player_CalcDamage returns and sets *hit_by_bomb to, and how
    // often it ran.
    int32_t damage;
    bool damage_by_bomb;
    int32_t damage_count;
    int32_t invulnerable_frames; // the last Player_MakeInvulnerable
    int32_t bomb_cooldown; // the last Player_SetBombCooldown
    // The Player_CheckLaserHit calls.
    struct {
        VEC3 pos;
        VEC3 size;
        VEC3 origin;
        float angle;
        bool can_graze;
    } laser_hits[FAKE_MAX_CALLS];
    int32_t laser_hit_count;
} FAKE_PLAYER;

// What g_Player shows, and what Player_IsYoukai answers.
extern PLAYER fake_PlayerState;
extern FAKE_PLAYER fake_Player;
extern FAKE_STAGE fake_Stage;
