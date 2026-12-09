#pragma once

// Runs the boss fights, whose opponents sit in boss/, draws the boss
// sprites, and applies the hits to a boss and runs its defeat.

#include "th01/assets/loaders/sprite_assets.h"
#include "th01/display/colors.h"
#include "th01/input.h"
#include "th01/orb.h"
#include "th01/wait.h"

#include "core/base/result.h"
#include "core/vfs/types.h"
#include "pc98/zun/pi.h"

#include <stdint.h>

typedef enum {
    BOSS_NONE,
    BOSS_SINGYOKU,
    BOSS_YUUGENMAGAN,
    BOSS_MIMA,
    BOSS_KIKURI,
    BOSS_ELIS,
    BOSS_SARIEL,
    BOSS_KONNGARA,
    BOSS_COUNT,
} BOSS;

typedef struct {
    int16_t hp;
    int16_t frame;
    int8_t phase;
} BOSS_STATE;

// What a battle call did. WAIT suspends the owning world until the next
// call; the other values ran the call, and the fight's end ones are for the
// caller to apply to the stage.
typedef enum {
    BOSS_WAIT,
    BOSS_RUNNING,
    // A regular defeat: the stage is cleared, and the player is marked hit
    // to leave it.
    BOSS_DEFEATED,
    // The final boss is beaten and the game is cleared.
    BOSS_GAME_CLEARED,
} BOSS_RESULT;

// The world state a boss borrows for one call.
typedef struct {
    const PTN *miko;
    const PTN *stage;
    const INPUT_SAMPLE *raw;
    uint64_t host_tick;
} BOSS_CONTEXT;

// One boss's lifecycle, with its own assets that gameplay never reads.
// Optional operations are nullptr.
typedef struct {
    size_t assets_size;
    RESULT (*load_assets)(VFS *files, const ALLOCATOR *allocator, void *out);
    // Resets the boss state, before the first fight of a game.
    void (*init)(void);
    // Selects g_Boss and binds the assets.
    void (*setup)(const void *assets, const BOSS_CONTEXT *ctx);
    bool (*resume_setup)(const void *assets, const BOSS_CONTEXT *ctx);
    void (*begin_entrance)(const void *assets);
    bool (*resume_entrance)(const void *assets, const BOSS_CONTEXT *ctx);
    BOSS_RESULT (*update)(const void *assets, const BOSS_CONTEXT *ctx);
    // The stage background, or nullptr for the stage group's.
    const PI_IMAGE *(*background)(const void *assets);
    // Runs when the stage objects have entered.
    void (*finish_entrance)(void);
    // Runs at the start of each life.
    void (*begin_life)(void);
    // Whether the first battle call runs at the start of each life.
    bool update_on_life_begin;
    // The battle music, or -1 for none started by gameplay.
    int8_t song;
} BOSS_OPPONENT;

#define BOSS_ENTITY_SLOTS 4
#define BOSS_ANIMATION_SLOTS 2

typedef struct {
    int16_t width_bytes;
    int16_t height;
    int16_t count;
    uint8_t slot;
} BOSS_METADATA;

typedef struct {
    int16_t left;
    int16_t right;
    int16_t top;
    int16_t bottom;
} BOSS_BOUNDS;

typedef struct {
    int16_t left;
    int16_t top;
    int16_t previous_left;
    int16_t previous_top;
    BOSS_METADATA sprites;
    BOSS_BOUNDS move_clamp;
    BOSS_BOUNDS orb_hitbox;
    int16_t image;
    int16_t lock_frame;
    bool orb_inactive;
} BOSS_ENTITY;

typedef struct {
    int16_t left;
    int16_t top;
    BOSS_METADATA sprites;
    uint8_t image;
} BOSS_ANIMATION;

typedef enum {
    BOSS_DEFEAT_REGULAR,
    BOSS_DEFEAT_SINGYOKU,
} BOSS_DEFEAT_KIND;

typedef enum {
    BOSS_DEFEAT_DONE,
    BOSS_DEFEAT_SCROLL_WAIT,
    BOSS_DEFEAT_WHITEOUT,
    BOSS_DEFEAT_WHITEOUT_DELAY,
    BOSS_DEFEAT_WHITEIN,
    BOSS_DEFEAT_WHITEIN_DELAY,
} BOSS_DEFEAT_PHASE;

typedef struct {
    BOSS_DEFEAT_PHASE phase;
    BOSS_DEFEAT_KIND kind;
    VSYNC_WAIT wait;
    int16_t top;
    int16_t bottom;
    int16_t frame;
} BOSS_DEFEAT;

typedef struct {
    int16_t frame;
    bool invincible;
} BOSS_HIT;

typedef struct {
    int16_t left;
    int16_t top;
    int16_t width_minus_shot;
    int16_t height_minus_shot;
} BOSS_SHOT_HITBOX;

// Raised after the active boss sets its HP, at setup and on resume; data is
// the int16_t HP, which a subscriber may change.
#define BOSS_EVENT_SETUP "boss/setup"

// Points to the active boss's own state, selected by its setup. The actor
// retains and writes this storage across fights. Boss_Init clears the
// selection.
extern const BOSS_STATE *const *const g_Boss;

// Clears the active boss selection for a new gameplay run.
void Boss_Init(void);

// Selects the active boss by its own state.
void Boss_Select(BOSS_STATE *state);

// Clears the active boss selection, for a stage that has no boss.
void Boss_Deselect(void);

// Raises BOSS_EVENT_SETUP with the active boss's HP.
void Boss_AnnounceSetup(void);

// Returns the value for the session difficulty, or normal for an unknown one.
int16_t Boss_PickByDifficulty(
    int16_t easy, int16_t normal, int16_t hard, int16_t lunatic);

// Loads the named BOS file.
RESULT Boss_LoadBos(
    VFS *files, const char *name, const ALLOCATOR *allocator, BOS *out);

// Loads the named PI image.
RESULT Boss_LoadBackground(
    VFS *files, const char *name, const ALLOCATOR *allocator, PI_IMAGE *out);

extern const BOSS_OPPONENT g_BossSingyoku;
extern const BOSS_OPPONENT g_BossYuugenMagan;
extern const BOSS_OPPONENT g_BossMima;
extern const BOSS_OPPONENT g_BossKikuri;
extern const BOSS_OPPONENT g_BossElis;
extern const BOSS_OPPONENT g_BossSariel;
extern const BOSS_OPPONENT g_BossKonngara;

// Returns the lifecycle of a boss other than BOSS_NONE.
const BOSS_OPPONENT *Boss_GetOpponent(BOSS boss);

// Clears borrowed sprite banks for a new gameplay session.
void BossEntity_InitAll(void);

// Borrows word-aligned BOS assets into a shared slot; rebinding changes the
// images of every entity that selects it. Keep sprites alive while bound.
RESULT BossEntity_Bind(BOSS_ENTITY *entity, uint8_t slot, const BOS *sprites);

// Copies only dimensions, image count and slot; retains positions and image.
void BossEntity_CopyMetadata(BOSS_ENTITY *entity, const BOSS_ENTITY *source);

// Sets current position and clamps without moving or changing previous state.
// Clamp edges are applied separately during movement, even if reversed.
void BossEntity_SetPosition(
    BOSS_ENTITY *entity, int16_t left, int16_t top, BOSS_BOUNDS clamp);

// Adjusts relative edges by the Orb hitbox size. Activation stays unchanged.
void BossEntity_SetOrbHitbox(BOSS_ENTITY *entity, BOSS_BOUNDS bounds);

// Tests inclusive bounds against the previous Orb coordinates.
bool BossEntity_HitTestOrb(const BOSS_ENTITY *entity);

// Saves the previous position, adds the deltas and applies the clamps.
void BossEntity_Move(BOSS_ENTITY *entity, int16_t delta_x, int16_t delta_y);

// Draws the entity's image from its slot with its retained dimensions.
// Put rounds left toward zero to eight pixels; Erase restores page 0.
void BossEntity_Put(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image);
void BossEntity_Erase(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image);
void BossEntity_RestorePut(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image);

// Requires row in 0..height-1. Restored lines rotate the mask word but shift
// signed RGB words arithmetically, retaining the source's edge artifacts.
void BossEntity_PutLine(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image,
    int16_t row);
void BossEntity_RestorePutLine(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image,
    int16_t row);

// Applies PutLine per sprite row at a sine-displaced X; wavelength is nonzero.
void BossEntity_WavePut(
    const BOSS_ENTITY *entity, int16_t left, int16_t top, int16_t image,
    int16_t wavelength, int16_t amplitude, int16_t phase);

// Restores the whole actor rectangle from page 1.
void BossEntity_EraseRect(const BOSS_ENTITY *entity);

// Moves and draws only at lock_frame 0, then counts up to lock_frames.
// With restore, restores the two old-edge strips and uses RestorePut.
void BossEntity_LockedMovePut(
    BOSS_ENTITY *entity, int16_t delta_x, int16_t delta_y, int16_t lock_frames,
    bool restore);

// BOSS_ANIMATION draws from the animation bank with the entity's sprite
// checks and drawing, so its functions live here under their own prefix.

// Borrows word-aligned BOS assets into an animation slot, as
// BossEntity_Bind does for the entity slots.
RESULT BossAnimation_Bind(
    BOSS_ANIMATION *animation, uint8_t slot, const BOS *sprites);

// Uses the normalized coverage of animation-bank assets without modifying
// their alpha. Unlike entity Put, ORs RGB even for transparent whole words.
void BossAnimation_Put(const BOSS_ANIMATION *animation);

RESULT BossDefeat_CheckSprites(const PTN *miko);

// Starts the defeat sequence; begin only when the previous one is done.
// Keep the bound storage alive and the bindings unchanged until completion.
void BossDefeat_Begin(BOSS_DEFEAT *defeat, BOSS_DEFEAT_KIND kind);

// Resumes the defeat sequence; returns true when done. The caller reports a
// regular defeat; SinGyoku's leaves the stage clear to the route chooser.
bool BossDefeat_Resume(
    BOSS_DEFEAT *defeat, const COLORS *post_defeat, const PTN *miko,
    const int16_t *origin_top);

// Applies Orb and bomb hits: flashes, decrements HP, reflects
// the Orb and adds hit_score. Shots hit even during invincibility.
// Capture boss_palette before battle: flashing changes saved and the DAC.
void BossHit_Update(
    BOSS_HIT *hit, int16_t *hp, const COLORS *boss_palette,
    const uint8_t *flash_colors, uint8_t flash_count, int16_t hit_score,
    bool orb_hit, BOSS_SHOT_HITBOX shot_hitbox);
