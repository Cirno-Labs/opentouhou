#pragma once

#include "th04/assets/sprites.h"
#include "th04/session.h"
#include "th04/transition.h"

#include "core/vfs.h"
#include "pc98/zun/math16.h"

typedef enum {
    BOSS_BACKGROUND_TILES_ALL,
    BOSS_BACKGROUND_ORANGE,
    BOSS_BACKGROUND_KURUMI,
    BOSS_BACKGROUND_ELLY,
} BOSS_BACKGROUND;

typedef enum {
    BOSS_TILES_NONE,
    BOSS_TILES_INVALIDATE,
    BOSS_TILES_ALL,
} BOSS_TILES;

typedef enum {
    BOSS_EXPLOSION_NONE = -1,
    BOSS_EXPLOSION_CIRCLE,
    BOSS_EXPLOSION_NW_SE,
    BOSS_EXPLOSION_SW_NE,
    BOSS_EXPLOSION_HORIZONTAL,
    BOSS_EXPLOSION_VERTICAL,
} BOSS_EXPLOSION;

typedef struct {
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t hp;
    uint8_t sprite;
    uint8_t phase;
    int16_t phase_frame;
    uint8_t damage;
    uint8_t mode;
    uint8_t angle;
    uint8_t phase_state;
    int16_t end_hp;
} BOSS_STATE;

typedef struct {
    uint8_t flag;
    uint8_t unused;
    MATH16_VECTOR target;
    MATH16_VECTOR origin;
    MATH16_VECTOR velocity;
    uint8_t padding[12];
} BOSS_RAY;

typedef struct {
    uint8_t pattern_group;
    uint8_t scythe_mode;
    uint8_t scythe_flag;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t scythe_frame;
    uint8_t scythe_angle;
    uint8_t scythe_speed;
    int8_t scythe_turn;
    int16_t orbit_frame;
} BOSS_ELLY;

typedef struct {
    BOSS_STATE state;
    uint8_t extra[16];
    MATH16_VECTOR hit_radius;
    bool timed_out;
    BOSS_RAY rays[33];
    BOSS_ELLY elly;
    uint8_t kurumi_turn_toggle;
    uint8_t kurumi_unknown;
} BOSS_FIGHT;

typedef struct {
    PATTERN_BANK intro;
    SPRITE_BANK backdrop;
    TRANSITION_MASKS masks;
    STAGE stage;
} BOSS_ASSETS;

typedef struct {
    MATH16_VECTOR player;
    bool bombing;
    uint16_t frame;
    uint8_t rank;
} BOSS_INPUT;

typedef struct {
    TRANSITION_STEP departure;
    bool palette_changed;
    bool defeated;
} BOSS_UPDATE;

typedef struct {
    BOSS_BACKGROUND bombing_background;
} BOSS;

typedef struct {
    void (*start_stage)(BOSS_FIGHT *fight, uint8_t rank);
    RESULT (*update)(
        BOSS_FIGHT *fight, const BOSS_INPUT *input, MATH16_VECTOR *homing,
        bool *player_hit, uint8_t *slowdown, BOSS_UPDATE *out);
    RESULT (*draw_background)(BOSS_FIGHT *fight, BOSS_TILES *tiles);
    RESULT (*draw_foreground)(
        BOSS_FIGHT *fight, const PATTERN_IMAGE patterns[256], uint16_t frame,
        bool *palette_changed);
    void (*fill_backdrop)(uint8_t color);
} BOSS_STRATEGY;

extern const BOSS_STRATEGY g_BossOrange;
extern const BOSS_STRATEGY g_BossKurumi;
extern const BOSS_STRATEGY g_BossElly;
extern const BOSS *const g_Boss;

// Loads the complete early-stage intro bank, colors-only backdrop and
// first 2048 mask bytes. Allows trailing mask bytes. Retains the intro
// palette without importing it. Game imports it at the original setup
// load point, before StartStage's Stage 1 overrides. Leaves out empty on
// failure.
RESULT Boss_Load(
    VFS *files, STAGE stage, const ALLOCATOR *allocator, BOSS_ASSETS *out);
void Boss_Free(BOSS_ASSETS *assets, const ALLOCATOR *allocator);

// Starts fresh MAIN state, including all retained case fields.
void Boss_Begin(void);
void Boss_End(void);

// Clears only the first 32 custom slots; retains the 33rd backing slot.
void Boss_ResetPool(void);

// Disables update/foreground dispatch. Clears phase, mode, phase_state,
// phase_frame, velocity, damage and the small explosion alive flags;
// sets timed_out. Retains positions, HP, sprite, angle, end_hp, extra
// bytes, custom slots, big explosion, Elly state and desired bomb renderer.
void Boss_Reset(void);

// Installs stage setup after Reset, borrowing assets until replacement or
// End. Retains unspecified state. Stage 1 sets palette zero's R/G quietly.
// Requires a supported stage, matching assets and rank 0..3.
void Boss_StartStage(const BOSS_ASSETS *assets, uint8_t rank);

// Enables update/foreground dispatch after pre-boss dialogue. Returns the
// normal background identity without changing the desired bomb background.
BOSS_BACKGROUND Boss_Activate(void);

// Runs one update or finishes the suspended departure continuation without
// rerunning the case prefix. Preserves incoming homing/hit/slowdown except
// where the source writes them. Commit outputs and departure operations
// immediately. Errors retain preceding effects and permit only End.
// Transition alone advances departure time; mirrors its clock into the
// actor after every step, including blocked and resumed steps. Rejects
// a nonterminating Orange selection only after a rejected draw revisits
// the initial random-ring cursor. Retains each draw/mode store and allows
// a successful candidate on the final wrap.
// Requires rank 0..3 for these early-stage variants.
// Reports defeated only for BONUS and ALL_CLEAR departure events.
// OR palette_changed into the pending palette-show latch.
RESULT Boss_Update(
    const BOSS_INPUT *input, MATH16_VECTOR *homing, bool *player_hit,
    uint8_t *slowdown, BOSS_UPDATE *out);

// Resumes after the real dialogue or next-stage wait returns. The next
// Update completes the suspended call before running another case prefix.
void Boss_ResumeDeparture(void);

// Uses the selected renderer's code identity with current actor, assets
// and backdrop-fill dispatch. NONE completes drawing here. INVALIDATE
// requests Game's full tiles_render actor-invalidation chain; ALL requests
// the complete tile restore. Elly's own invalidation precedes that request.
RESULT Boss_DrawBackground(BOSS_BACKGROUND background, BOSS_TILES *tiles);

// Borrows current pattern bindings. Advances explosions and palette tone
// at the original late draw point. ORs actual changes into palette_changed.
// Reports missing patterns or invalid primitive arguments at their use;
// retains preceding effects and permits only End after failure.
RESULT Boss_DrawForeground(
    const PATTERN_IMAGE patterns[256], uint16_t frame, bool *palette_changed);

// Strategy operations; all state belongs to this Boss owner.
bool Boss_Hit(BOSS_FIGHT *fight, const BOSS_INPUT *input);
void Boss_HitInvincible(BOSS_FIGHT *fight, const BOSS_INPUT *input);
void Boss_AddSmallExplosion(const BOSS_FIGHT *fight, BOSS_EXPLOSION kind);
void Boss_AddBigExplosion(const BOSS_FIGHT *fight, BOSS_EXPLOSION kind);
void Boss_AddBonus(BOSS_FIGHT *fight, uint16_t units);
void Boss_DropItems(const BOSS_FIGHT *fight);
void Boss_NextPhase(BOSS_FIGHT *fight, BOSS_EXPLOSION kind, int16_t end_hp);
void Boss_UpdateDefeat(
    BOSS_FIGHT *fight, const BOSS_INPUT *input, MATH16_VECTOR *homing,
    uint8_t *slowdown, BOSS_UPDATE *out);

// Retains the selection across Reset and Activate. Game selects TILES_ALL
// explicitly at the stage_runtime_init point.
void Boss_SetBombingBackground(BOSS_BACKGROUND background);
void Boss_DrawBackdrop(int16_t left, int16_t top, uint8_t color);

// Wraps the WORD mask cursor; reports offsets outside the owned bank.
RESULT Boss_DrawEntrance(int16_t cel);
RESULT Boss_DrawPattern(
    const PATTERN_IMAGE patterns[256], uint16_t pattern, int16_t left,
    int16_t top, bool white, bool large);
RESULT Boss_DrawExplosions(
    const PATTERN_IMAGE patterns[256], bool *palette_changed);
