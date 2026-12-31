#pragma once

#include "th11/mesh.h"
#include "th11/player/shots.h"

// Runs the partner's special of each character and partner pair. The
// special clears bullets and enemies, damages them and can guard the player.

typedef struct BOMB BOMB;

// Holds what a special reads from the player and the stage, and the calls
// it changes them with. Every pointer stays valid until Bomb_Remove.
typedef struct {
    PLAYER_MOVEMENT *movement;
    PLAYER_SHOTS *shots;
    const uint32_t *player_flags;
    // Points at SPELL_CARD::active, which is set while a card runs.
    const bool *spell_active;
    const int32_t *player_mode;
    // Points at the frames since the spell card started.
    const int32_t *spell_age;
    const int32_t *spell_id;
    // Clears the player flags in clear, then sets those in set.
    void (*set_player_flags)(uint32_t clear, uint32_t set);
    void (*set_player_mode)(PLAYER_MODE mode);
    void (*set_invulnerable_frames)(int32_t frames);
    // Forfeits the capture of the running spell card.
    void (*lose_capture)(void);
    // Counts a special for the stage's event counter.
    void (*count_bomb)(void);
    // Clears the enemies in the circle; items lets them drop their items.
    void (*clear_enemies_in_radius)(VEC3 pos, float radius, bool items);
    // Clears the enemies in the circle like clear_enemies_in_radius, and
    // fires a player retaliation shot from each.
    void (*clear_enemies_with_retaliation)(VEC3 pos, float radius, bool items);
    // Clears the enemies in the band that BulletPool_ClearBand clears for
    // bullets, half_width wide on each side.
    void (*clear_enemies_in_band)(VEC3 pos, float half_width, bool items);
} BOMB_INPUT;

// Holds the calls of one partner's special.
typedef struct {
    // Begins the special once Bomb_Start has set up its common state.
    void (*start)(BOMB *bomb, const BOMB_INPUT *input);
    // Runs one frame; returns true when the special has ended.
    bool (*update)(BOMB *bomb, const BOMB_INPUT *input);
    // Clears what the special covers this frame.
    void (*apply_effects)(BOMB *bomb, const BOMB_INPUT *input);
    // Returns the damage to a target box, or is null for no damage.
    int32_t (*calc_damage)(BOMB *bomb, VEC3 pos, VEC3 full_size);
} BOMB_STRATEGY;

struct BOMB {
    bool running;
    // Counts the frames since the special started.
    FRAME_TIMER timer;
    // Counts the frames since a special's blast went off.
    FRAME_TIMER detonation_timer;
    ANM_ID vm;
    ANM_ID auxiliary_vm;
    // Holds the center in play area coordinates.
    VEC3 pos;
    float radius;
    // Holds how much the radius grows per frame.
    float radius_step;
    // Records that it started 60 frames or more into a spell card.
    bool late_in_card;
    MESH mesh;
    // Points at the special of the registered character and partner.
    const BOMB_STRATEGY *strategy;
    // Points at the registered input; null while no special is registered.
    const BOMB_INPUT *input;
};

typedef enum {
    BOMB_STARTED,
    BOMB_BUSY, // a special was already running
} BOMB_START;

extern const BOMB *const g_Bomb;
extern const BOMB_STRATEGY g_BombYukari;
extern const BOMB_STRATEGY g_BombSuika;
extern const BOMB_STRATEGY g_BombAya;
extern const BOMB_STRATEGY g_BombAlice;
extern const BOMB_STRATEGY g_BombPatchouli;
extern const BOMB_STRATEGY g_BombNitori;

// Registers the special for the session's character and partner. Fails
// unless input sets every field and the player's scripts are loaded.
RESULT Bomb_Register(const BOMB_INPUT *input);

// Removes the special. Removing Nitori's running shield refunds 10 power.
void Bomb_Remove(void);

// Starts the special, or returns BOMB_BUSY if one is already running.
BOMB_START Bomb_Start(void);

// Returns the damage that the running special deals to the box of full_size
// centered on pos, or 0 when none runs. It deals damage on every call, so
// the caller skips it on frames where the game frame did not change.
int32_t Bomb_CalcDamage(VEC3 pos, VEC3 full_size);

// Starts the player's script at pos in the play area, on the player shots'
// layer.
ANM_ID Bomb_Spawn(int32_t script, VEC3 pos);

// Clears the bullets and enemies in the circle, dropping items only outside
// spell cards. A restricted spell card shrinks the circle for enemies to
// a third.
void Bomb_ClearCircle(const BOMB_INPUT *input, VEC3 pos, float radius);

// Clears the bullets, enemies and lasers in the special's circle, as
// Bomb_ClearCircle does.
void Bomb_ApplyEffects(BOMB *bomb, const BOMB_INPUT *input);
