#pragma once

#include "th11/mesh.h"
#include "th11/player/shots.h"

// Owns partner specials, their animation lifetimes, meshes and damage sampling.
// Borrows live controller and spell facts and synchronous actor owner methods.

typedef struct BOMB BOMB;

// Keeps every reference and method live until removal, including mutations
// inside clear calls. Owner methods perform the complete native operation.
// count_bomb increments the enemy manager's wrapped special-event counter.
typedef struct {
    PLAYER_MOVEMENT *movement;
    PLAYER_SHOTS *shots;
    const uint32_t *player_flags;
    const uint32_t *spell_flags;
    const int32_t *player_mode;
    const int32_t *spell_age;
    const int32_t *spell_id;
    void (*set_player_flags)(uint32_t clear, uint32_t set);
    void (*set_player_mode)(int32_t mode);
    void (*set_invulnerable_frames)(int32_t frames);
    void (*lose_capture)(void);
    void (*count_bomb)(void);
    void (*clear_enemies_in_radius)(VEC3 pos, float radius, bool items);
    void (*clear_enemies_with_retaliation)(VEC3 pos, float radius, bool items);
    void (*clear_enemies_in_band)(VEC3 pos, float half_width, bool items);
} BOMB_INPUT;

typedef struct {
    void (*start)(BOMB *bomb, const BOMB_INPUT *input);
    bool (*update)(BOMB *bomb, const BOMB_INPUT *input);
    void (*apply_effects)(BOMB *bomb, const BOMB_INPUT *input);
    int32_t (*calc_damage)(BOMB *bomb, VEC3 pos, VEC3 full_size);
} BOMB_STRATEGY;

struct BOMB {
    bool running;
    FRAME_TIMER timer;
    FRAME_TIMER detonation_timer;
    ANM_ID vm;
    ANM_ID auxiliary_vm;
    VEC3 pos;
    float radius;
    float radius_step;
    bool late_in_card;
    MESH mesh;
    const BOMB_STRATEGY *strategy;
    const BOMB_INPUT *input;
};

typedef enum {
    BOMB_STARTED,
    BOMB_BUSY,
} BOMB_START;

extern const BOMB *const g_Bomb;
extern const BOMB_STRATEGY g_BombYukari;
extern const BOMB_STRATEGY g_BombSuika;
extern const BOMB_STRATEGY g_BombAya;
extern const BOMB_STRATEGY g_BombAlice;
extern const BOMB_STRATEGY g_BombPatchouli;
extern const BOMB_STRATEGY g_BombNitori;

// Registers calc17 with initialized movement/shots and loaded player slot7
// and text slot0. Replaces a registration, refunding an active Nitori shield.
RESULT Bomb_Register(const BOMB_INPUT *input);
void Bomb_Remove(void);

// Starts the selected partner special, or preserves an already running one.
BOMB_START Bomb_Start(void);

// Samples the active special. The controller applies its changed-frame gate
// before calling this, as for Player_CalcShotDamage.
int32_t Bomb_CalcDamage(VEC3 pos, VEC3 full_size);

// Starts a positioned primary animation using the gameplay generator.
ANM_ID Bomb_Spawn(int32_t script, VEC3 pos);

// Clears bullets and actors with the entry spell radius adjustment. Reloads
// spell flags only for the subsequent laser operation in Bomb_ApplyEffects.
void Bomb_ClearCircle(const BOMB_INPUT *input, VEC3 pos, float radius);
void Bomb_ApplyEffects(BOMB *bomb, const BOMB_INPUT *input);
