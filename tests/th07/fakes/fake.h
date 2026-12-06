#pragma once

// The state of the th07 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use. A hook, when set, runs inside the call it is named after.

#include "th07/ascii.h"
#include "th07/bomb.h"
#include "th07/effect.h"
#include "th07/enemy.h"
#include "th07/enemy/ecl/ecl.h"
#include "th07/enemy/ecl/file.h"
#include "th07/gui.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/scene.h"
#include "th07/scenes/gameplay.h"
#include "th07/stage.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

#define FAKE_MAX_CALLS 64

typedef struct {
    VEC3 pos;
    int32_t value;
    uint32_t color;
    // Ascii_AddPopup2 made it.
    bool second;
} FAKE_ASCII_POPUP;

typedef struct {
    ASCII_TEXT state; // what g_AsciiText shows
    FAKE_ASCII_POPUP popups[FAKE_MAX_CALLS];
    int32_t popup_count;
    int16_t summary_interrupt;
    void (*on_initialize)(void);
} FAKE_ASCII;

typedef struct {
    VEC3 pos;
    float radius;
    float growth;
    int32_t frames;
    ITEM_TYPE item;
} FAKE_CLEAR_CIRCLE;

typedef struct {
    // Shown as g_Bomb. Bomb_Start sets running and focused, and Bomb_Reset
    // clears running.
    BOMB state;
    // What Bomb_Start and Bomb_Update return. Bomb_Reset sets it to keep
    // the speed scale at 1 and the flat star score.
    BOMB_RESULT result;
    int32_t reset_count;
    int32_t start_count;
    int32_t update_count;
    int32_t clear_count;
    int32_t draw_count;
    // What Bomb_DamageEnemy returns.
    int32_t damage;
    int32_t hits;
    FAKE_CLEAR_CIRCLE circles[FAKE_MAX_CALLS];
    int32_t circle_count;
} FAKE_BOMB;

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
    // Hold the callbacks of the chain slots that Bullet_Register takes.
    CHAIN_STATUS (*calc)(void *arg);
    CHAIN_STATUS (*draw)(void *arg);
    RESULT (*on_register)(void);
    void (*on_remove)(void);
    void (*on_update)(void);
    void (*on_clear_to_items)(void);
    void (*on_draw_lasers)(void);
    void (*on_draw_bullets)(void);
} FAKE_BULLET;

typedef struct {
    // What EnemyEcl_GetTimeline returns for each index, and how many there are.
    const ECL_TIMELINE_ENTRY *timelines[ECL_TIMELINE_COUNT];
    int32_t timeline_count;
} FAKE_ECL_FILE;

typedef struct {
    int16_t starts[FAKE_MAX_CALLS];
    int32_t start_count;
    int32_t run_count;
    // EnemyEcl_RunEnemy returns what this returns, when set.
    ECL_RUN (*on_run)(ENEMY *enemy);
} FAKE_ECL;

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
    // Effect_SpawnReserved starts reserved[slot] with a fresh script and
    // records its type.
    EFFECT reserved[EFFECT_RESERVED_COUNT];
    EFFECT_TYPE reserved_types[EFFECT_RESERVED_COUNT];
    void (*on_spawn_reserved)(EFFECT *effect);
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_EFFECT;

typedef struct {
    int32_t clamp_count;
    int32_t renew_count;
    int32_t release_orbits_count;
    int32_t clear_count;
    int32_t clear_max_bonus;
    int32_t clear_start;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
    RESULT (*on_load)(void);
    void (*on_free)(void);
} FAKE_ENEMY;

typedef struct {
    bool msg_running;
    bool msg_holds_timeline;
    bool msg_skippable;
    bool loading_shown;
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
    int32_t cherry_full_popup_count;
    int32_t cherry_full_popup;
    int32_t border_start_popup_count;
    int32_t border_bonus_popup_count;
    int32_t border_bonus_popup;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
    GUI_RESULT result; // what Gui_Update returns
    CHAIN_STATUS (*calc)(void *arg); // what Gui_Register was given
    int32_t next_stage_shown;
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
    int32_t clears_to_ask; // the next Item_Update calls that ask for a clear
    void (*on_reset)(void);
    void (*on_update)(void);
    void (*on_spawn_drops)(void);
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
    // What Player_GetAngleFrom returns.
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
    int32_t border_starts;
    int32_t border_ends;
    // What Player_IsBombing returns.
    bool bombing;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_PLAYER;

typedef struct {
    // What Player_CalcDamage returns.
    int32_t damage;
    bool hit_by_bomb;
    int32_t damage_count;
    // Player_CalcDamage returns what this returns, when set.
    int32_t (*on_calc_damage)(VEC3 pos, VEC3 size, bool *hit_by_bomb);
} FAKE_PLAYER_SHOTS;

typedef struct {
    // The REPLAY_EVENT bits marked, and how many marks.
    uint32_t events;
    int32_t event_count;
    int32_t pause_marks; // calls of Replay_MarkPause
    REPLAY_PLAYBACK playback; // what g_ReplayPlayback shows
    // What Replay_HasStage returns for each stage.
    bool has_stage[9];
    int32_t resave_count;
    RESULT (*on_register)(REPLAY_MODE mode, const char *path);
    void (*on_end_stage)(void);
} FAKE_REPLAY;

typedef struct {
    // Saves_LoadHighScoreLists runs this.
    void (*on_load_score_lists)(void);
    // Saves_GetHighScore answers this, when set.
    uint32_t (*on_get_high_score)(uint8_t *continues);
    // Saves_PutReplayFile runs this, which then owns the data.
    void (*on_put_replay_file)(const char *path, uint8_t *data, size_t size);
} FAKE_SAVES;

// Counts the events that Scene_Notify takes, by the move that th07's
// table makes of them: RESUME_GAME pops, the openings push, DONE pops or
// switches by the scene that sends it, the rest switch.
typedef struct {
    int32_t request_count;
    SCENE_EVENT last_request;
    int32_t push_count;
    SCENE_EVENT last_push;
    int32_t pop_count;
    int32_t done_count;
    // Whether Scene_IsOpen shows the pause: PAUSE opens it and
    // RESUME_GAME closes it.
    bool paused;
    // What g_SceneStack shows.
    SCENE_STACK stack;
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
    int32_t sounds[FAKE_MAX_CALLS];
    int32_t sound_count;
    const char *music;
    int32_t music_plays;
    int32_t music_stops;
    int32_t music_pauses;
    int32_t music_fades;
    float music_fade;
    void (*on_queue)(int32_t sound);
    void (*on_play_music)(const char *path);
    void (*on_stop_music)(void);
    void (*on_pause_music)(void);
} FAKE_SOUND;

typedef struct {
    STAGE state; // what g_Stage shows
    uint32_t tint;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_STAGE;

typedef struct {
    int32_t register_count;
    bool register_next_stage;
    bool register_retry;
    int32_t remove_count;
    bool remove_next_stage;
    // The begin of g_SceneGameplay returns what this returns, when set.
    RESULT (*on_register)(void);
    SCENE_EVENT_START_ARGS start; // the payload of the last begin that had one
    GAMEPLAY state; // what g_Gameplay shows
} FAKE_GAMEPLAY;

typedef struct {
    int32_t starts;
    int32_t stops;
    int32_t measures;
} FAKE_GAME_TIMER;

extern FAKE_ASCII fake_Ascii;
extern FAKE_BOMB fake_Bomb;
extern FAKE_BULLET fake_Bullet;
// The bullets behind g_Bullets, which tests fill.
extern BULLET_MANAGER fake_Bullets;
extern FAKE_ECL_FILE fake_EclFile;
extern FAKE_ECL fake_Ecl;
extern FAKE_EFFECT fake_Effect;
extern FAKE_ENEMY fake_Enemy;
// What g_Enemies shows.
extern ENEMY_MANAGER fake_Enemies;
extern FAKE_GAMEPLAY fake_Gameplay;
extern FAKE_GAME_TIMER fake_GameTimer;
extern FAKE_GUI fake_Gui;
// What g_Gui shows.
extern GUI fake_GuiState;
// What g_Player shows.
extern PLAYER fake_PlayerState;
extern FAKE_ITEM fake_Item;
extern FAKE_PLAYER fake_Player;
extern FAKE_PLAYER_SHOTS fake_PlayerShots;
extern PLAYFIELD fake_Playfield;
extern FAKE_REPLAY fake_Replay;
extern FAKE_SAVES fake_Saves;
extern FAKE_SCENE fake_Scene;
extern FAKE_SCREEN_EFFECT fake_ScreenEffect;
extern FAKE_SOUND fake_Sound;
extern FAKE_STAGE fake_Stage;
