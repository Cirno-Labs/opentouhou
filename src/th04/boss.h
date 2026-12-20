#pragma once

#include "th04/assets/loaders/sprite_assets.h"
#include "th04/session.h"
#include "th04/transition.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/math16.h"

typedef enum {
    BOSS_BACKGROUND_TILES_ALL,
    BOSS_BACKGROUND_ORANGE,
    BOSS_BACKGROUND_KURUMI,
    BOSS_BACKGROUND_ELLY,
    BOSS_BACKGROUND_OPPONENT,
    BOSS_BACKGROUND_YUUKA5,
    BOSS_BACKGROUND_YUUKA6,
    BOSS_BACKGROUND_EXTRA,
} BOSS_BACKGROUND;

typedef enum {
    BOSS_PATTERN_NORMAL,
    BOSS_PATTERN_WHITE,
    BOSS_PATTERN_LARGE,
    BOSS_PATTERN_ROLL,
    BOSS_PATTERN_WHITE_ROLL,
    BOSS_PATTERN_TRAIL,
    BOSS_PATTERN_ZOOM,
    BOSS_PATTERN_RED,
} BOSS_PATTERN;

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
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR center;
    MATH16_VECTOR origin;
    MATH16_VECTOR velocity;
    uint16_t spin_time;
    int16_t distance;
    int16_t unknown;
    uint8_t padding[4];
    uint8_t move_speed;
    int8_t angle_speed;
} BOSS_ORB;

typedef struct {
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR center;
    int16_t pattern;
    uint8_t padding[8];
    int16_t distance;
    int16_t moveout_speed;
    int16_t hp;
    int16_t damage;
    uint8_t unused;
    int8_t angle_speed;
} BOSS_BIT;

typedef struct {
    uint8_t flag;
    uint8_t angle;
    MATH16_VECTOR center;
    uint8_t unused_position[4];
    MATH16_VECTOR velocity;
    uint16_t age;
    int16_t filled_radius;
    int16_t ring_distance;
    int16_t hp;
    int16_t damage;
    uint8_t speed;
    uint8_t padding;
} BOSS_CROSS;

typedef struct {
    uint8_t unused[2];
    MATH16_VECTOR position;
    uint8_t padding[20];
} BOSS_COLUMN;

typedef enum {
    BOSS_BIT_FIRE_NONE,
    BOSS_BIT_FIRE_SPREAD = 0x3494,
    BOSS_BIT_FIRE_SINGLE = 0x35d1,
} BOSS_BIT_FIRE;

typedef struct {
    BOSS_ORB scratch;
    int8_t angle_delta;
    uint8_t orb_pattern;
    uint8_t trail_visible;
    uint8_t pattern8_angle;
    uint8_t pulse_direction;
} BOSS_REIMU;

typedef struct {
    int16_t center_x[4];
    int16_t center_y[4];
    uint8_t previous_mode;
    uint8_t previous_alive;
    uint8_t palette_direction;
    uint8_t angle_speed;
    uint8_t alive;
    uint8_t bitless_cycle;
    uint8_t variant;
    uint16_t fire;
} BOSS_MARISA;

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
    int16_t sweep_x;
    uint8_t cloud_step;
    uint8_t cloud_accumulator;
    uint8_t palette_tone;
    uint8_t move_state;
} BOSS_YUUKA5;

typedef struct {
    uint8_t sprite_flag;
    uint8_t fly_path;
    int16_t animation_frame;
    uint8_t aux_flag;
    MATH16_VECTOR mirror;
    uint8_t mirror_state;
    uint8_t mirror_damage;
    uint8_t previous_pattern;
    uint8_t body_flash;
    uint8_t mirror_flash;
} BOSS_YUUKA6;

typedef struct {
    int16_t wave_target;
    uint8_t wave_amplitude;
    uint8_t flash;
} BOSS_GENGETSU;

typedef enum {
    BOSS_MUGETSU_FIRST,
    BOSS_MUGETSU_TELEPORT,
    BOSS_MUGETSU_LONG_TELEPORT,
} BOSS_MUGETSU_TRANSITION;

typedef struct {
    MATH16_VECTOR anchor;
    int16_t gather_offset;
    BOSS_MUGETSU_TRANSITION transition;
    uint8_t cycle;
    uint8_t flash;
} BOSS_MUGETSU;

typedef struct {
    BOSS_STATE state;
    uint8_t extra[16];
    MATH16_VECTOR hit_radius;
    bool timed_out;
    union {
        BOSS_RAY rays[33];
        BOSS_ORB orbs[33];
        BOSS_BIT bits[33];
        BOSS_CROSS crosses[33];
        BOSS_COLUMN columns[33];
    };
    BOSS_ELLY elly;
    uint8_t kurumi_turn_toggle;
    uint8_t kurumi_unknown;
    BOSS_REIMU reimu;
    BOSS_MARISA marisa;
    BOSS_YUUKA5 yuuka5;
    BOSS_YUUKA6 yuuka6;
    BOSS_GENGETSU gengetsu;
    BOSS_MUGETSU mugetsu;
    uint8_t bomb_invincibility;
} BOSS_FIGHT;

typedef struct {
    BFNT_PATTERN_BANK intro;
    SPRITE_BANK backdrop;
    SPRITE_BANK alternate_backdrop;
    TRANSITION_MASKS masks;
    TRANSITION_MASKS alternate_masks;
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
    bool start_title;
    uint8_t bgm_title;
} BOSS_UPDATE;

typedef struct {
    BOSS_BACKGROUND bombing_background;
} BOSS;

typedef struct {
    void (*start_stage)(BOSS_FIGHT *fight, uint8_t rank);
    RESULT (*update)(
        BOSS_FIGHT *fight, const BOSS_INPUT *input, MATH16_VECTOR *homing,
        bool *player_hit, uint8_t *slowdown, BOSS_UPDATE *out);
    // Both Yuuka and Extra cases use the owner renderer and leave this null.
    RESULT (*draw_background)(BOSS_FIGHT *fight, BOSS_TILES *tiles);
    RESULT (*draw_foreground)(
        BOSS_FIGHT *fight, const BFNT_PATTERN_IMAGE patterns[256],
        uint16_t frame, bool *palette_changed);
    void (*fill_backdrop)(uint8_t color);
} BOSS_OPPONENT;

extern const BOSS_OPPONENT g_BossOrange;
extern const BOSS_OPPONENT g_BossKurumi;
extern const BOSS_OPPONENT g_BossElly;
extern const BOSS_OPPONENT g_BossReimu;
extern const BOSS_OPPONENT g_BossMarisa;
extern const BOSS_OPPONENT g_BossYuuka5;
extern const BOSS_OPPONENT g_BossYuuka6;
extern const BOSS_OPPONENT g_BossGengetsu;
extern const BOSS_OPPONENT g_BossMugetsu;
extern const BOSS *const g_Boss;

// Loads the Stage 1..6 first 2048 mask bytes. Extra loads both sisters'
// masks and colors-only backdrops, without an intro bank. Stages 1..5 load a
// colors-only backdrop, and Stages 1..4 also load an intro bank.
// Stage 4 owns both opponent backdrops.
// Allows trailing mask bytes. Retains the intro
// palette without importing it. Game imports it at the original setup
// load point, before StartStage's Stage 1 overrides. The allocator keeps
// all storage, including partial loads.
RESULT Boss_Load(
    VFS *files, STAGE stage, const ALLOCATOR *allocator, BOSS_ASSETS *out);

// Starts fresh MAIN state, including all retained case fields.
void Boss_Begin(void);
void Boss_End(void);

// Clears only the first 32 custom slots; retains the 33rd backing slot.
void Boss_ResetPool(void);

// Disables update/foreground dispatch. Clears phase, mode, phase_state,
// phase_frame, velocity, damage and the small explosion alive flags;
// sets timed_out. Retains positions, HP, sprite, angle, end_hp, extra
// bytes, custom slots, big explosion, case state and desired bomb renderer.
void Boss_Reset(void);

// Installs stage setup after Reset, borrowing assets until replacement or
// End. Retains unspecified state. Stage 1 sets palette zero's R/G quietly.
// Selects the opposite character on Stage 4. Requires matching assets,
// rank 0..3, or rank 4 for Extra, and a valid player character.
// Stage 6 accepts empty image banks
// and clears the previous backdrop borrow while retaining its fill callback.
void Boss_StartStage(const BOSS_ASSETS *assets, uint8_t rank, CHARACTER player);

// Enables update/foreground dispatch after pre-boss dialogue. Returns the
// normal background identity without changing the desired bomb background.
BOSS_BACKGROUND Boss_Activate(void);

// Returns the retained phase throughout Begin..End, including pre-boss frames.
uint8_t Boss_GetPhase(void);

// Returns nonnegative active HP, or zero before activation. Requires
// Begin..End.
int32_t Boss_GetHp(void);

// Runs one update or finishes the suspended departure continuation without
// rerunning the case prefix. Preserves incoming homing/hit/slowdown except
// where the source writes them. Commit outputs and departure operations
// immediately. Errors retain preceding effects and permit only End.
// Transition alone advances departure time; mirrors its clock into the
// actor after every step, including blocked and resumed steps. Rejects
// a nonterminating mode selection only after a rejected draw revisits
// the initial random-ring cursor. Retains each draw/mode store and allows
// a successful candidate on the final wrap.
// Requires rank 0..3 for ordinary stages, or rank 4 for Extra.
// Returns the Gengetsu title after the suspended Mugetsu call, without an
// update of the new controller. Its foreground is already selected.
// Reports defeated only for BONUS and ALL_CLEAR departure events.
// OR palette_changed into the pending palette-show latch.
RESULT Boss_Update(
    const BOSS_INPUT *input, MATH16_VECTOR *homing, bool *player_hit,
    uint8_t *slowdown, BOSS_UPDATE *out);

// Resumes after the real dialogue or next-stage wait returns. The next
// Update completes the suspended call before running another case prefix.
// Mugetsu's dialogue return installs Gengetsu, retaining shared actors,
// shield and case state; its first update waits until the next iteration.
void Boss_ResumeDeparture(void);

// Uses the selected renderer's code identity with current actor, assets
// and backdrop-fill dispatch. NONE completes drawing here. INVALIDATE
// requests Game's full tiles_render actor-invalidation chain; ALL requests
// the complete tile restore. Elly's own invalidation precedes that request.
RESULT Boss_DrawBackground(
    BOSS_BACKGROUND background, const BFNT_PATTERN_IMAGE patterns[256],
    BOSS_TILES *tiles, bool *palette_changed);

// Borrows current pattern bindings. Advances explosions and palette tone
// at the original late draw point. ORs actual changes into palette_changed.
// Reports missing patterns or invalid primitive arguments at their use;
// retains preceding effects and permits only End after failure.
RESULT Boss_DrawForeground(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t frame,
    bool *palette_changed);

// Opponent operations; all state belongs to this Boss owner.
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

// Runs the shared opponent renderer with current assets and retained mask
// color. Preserves filler, picture and one-mask paint order on entrance.
RESULT Boss_DrawOpponentBackground(BOSS_FIGHT *fight, BOSS_TILES *tiles);
void Boss_FillOpponentBackdrop(uint8_t color);

// Wraps the WORD mask cursor; reports offsets outside the owned bank.
RESULT Boss_DrawEntrance(int16_t cel);

// Resolves the current binding at use. TRAIL ORs alpha into blue/intensity
// while retaining red/green. Reports missing patterns or unsupported
// primitive geometry before that draw, retaining preceding effects.
RESULT Boss_DrawPattern(
    const BFNT_PATTERN_IMAGE patterns[256], uint16_t pattern, int16_t left,
    int16_t top, BOSS_PATTERN kind);
RESULT Boss_DrawExplosions(
    const BFNT_PATTERN_IMAGE patterns[256], bool *palette_changed);
