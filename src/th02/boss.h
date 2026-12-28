#pragma once

#include "th02/assets/loaders/sprite_assets.h"
#include "th02/dialogue.h"
#include "th02/display/patterns.h"
#include "th02/input.h"
#include "th02/playfield.h"
#include "th02/session.h"
#include "th02/wait.h"

#include "pc98/zun/palette.h"

#define BOSS_DEFEAT_INVINCIBILITY_FRAMES 200

// WAIT suspends the operation without advancing world clocks.
typedef enum {
    BOSS_WAIT = -1,
    BOSS_RUNNING = 1,
    BOSS_FINISHED = 2,
} BOSS_RESULT;

typedef struct {
    ENTITY_POINT position[2];
    int16_t phase_frame;
    int16_t damage;
    int16_t sprite;
    uint8_t defeated;
    uint8_t hit_flash;
    uint8_t angle;
} BOSS_STATE;

// Raised at each boss phase start; subscribers may change its damage.
#define BOSS_EVENT_PHASE "boss/phase"

// The damage counter, which subscribers may change, and the defeat threshold.
typedef struct {
    int16_t *damage;
    int16_t threshold;
} BOSS_PHASE_EVENT;

// The banks one fight runs with, from Boss_BeginFight to Boss_EndFight.
typedef struct {
    PATTERN_BANK *patterns;
    const BOSS_ASSETS *assets;
} BOSS_FIGHT;

// The dialogue state that every boss talk shares, reset at stage entry.
typedef struct {
    DIALOGUE_SEQUENCE sequence;
    DIALOGUE_RUNTIME runtime;
    DIALOGUE_SUMMON summon;
    WAIT wait;
} BOSS_TALK;

// Selects when the common talk flow starts the boss music.
typedef enum {
    // As the pre-fight dialogue starts.
    BOSS_TALK_MUSIC_BEFORE,
    // As the reveal fades in.
    BOSS_TALK_MUSIC_REVEAL,
    // Once the pre-fight dialogue ends.
    BOSS_TALK_MUSIC_AFTER,
} BOSS_TALK_MUSIC;

// One stage's common talk flow; with place set it also places and reveals the
// boss. The talk's keys go to the stage after each update.
typedef struct {
    // One-time setup before the pre-fight dialogue's first box.
    void (*prepare)(BOSS_STATE *boss);
    void (*place)(BOSS_STATE *boss);
    // Draws the reveal; required with place.
    void (*draw_scene)(const BOSS_STATE *boss, const PATTERN_BANK *patterns);
    // Swaps in the boss's own combat bank before its reveal.
    void (*select_patterns)(
        PATTERN_BANK *patterns, const BOSS_ASSETS *assets, int bank);
    // Disables the tile background before the intro box; requires place.
    bool extra_background;
    BOSS_TALK_MUSIC music;
} BOSS_TALK_HOOKS;

// A boss's own pre- and post-fight dialogue, run instead of the common flow.
typedef struct {
    void (*begin)(
        BOSS_TALK *talk, BOSS_STATE *boss, const BOSS_FIGHT *fight, bool post);
    // Returns true when the dialogue is done.
    bool (*update)(
        BOSS_TALK *talk, BOSS_STATE *boss, const BOSS_FIGHT *fight, bool post,
        const INPUT_SAMPLE *input);
} BOSS_TALK_CUSTOM;

// One boss's lifecycle, calling back into the shared boss state.
typedef struct {
    // Resets the boss's state, once at program start.
    void (*init)(void);
    // Starts the fight; places the boss when the stage has no dialogue text.
    void (*begin)(BOSS_STATE *boss, const BOSS_FIGHT *fight);
    void (*invalidate)(BOSS_STATE *boss, bool reduce_effects);
    BOSS_RESULT (*update)(BOSS_STATE *boss, const BOSS_FIGHT *fight);
    // Runs mid-fight dialogue (Mima's form change) while update returns
    // BOSS_WAIT.
    BOSS_RESULT (*transition)(
        BOSS_TALK *talk, BOSS_STATE *boss, const BOSS_FIGHT *fight,
        const INPUT_SAMPLE *input);
    // Whether a fight ends with the shared post-battle dialogue.
    bool post_dialogue;
    // Optional midboss operations, nullptr when the stage has none.
    bool (*midboss_invalidate)(BOSS_STATE *boss);
    void (*midboss_update)(
        BOSS_STATE *boss, const PATTERN_BANK *patterns, uint8_t difficulty);
    BOSS_TALK_HOOKS talk;
    // Replaces talk when set.
    const BOSS_TALK_CUSTOM *custom_talk;
} BOSS_OPPONENT;

// Stage 1's boss; shares her pattern bank with the stage 1 midboss.
extern const BOSS_OPPONENT g_BossRika;

// Stage 2's boss; shares her pattern bank with the stage 2 midboss.
extern const BOSS_OPPONENT g_BossMeira;

// Stage 3's boss: four elemental stones, without a midboss of their own.
extern const BOSS_OPPONENT g_BossStones;

// Stage 4's boss, with Mima revealed beside her; has her own midboss.
extern const BOSS_OPPONENT g_BossMarisa;

// Stage 5's boss; a losing continue or the true ending adds a final attack.
extern const BOSS_OPPONENT g_BossMima;

// Stage 6's boss, in a bare white room; has her own midboss tiles.
extern const BOSS_OPPONENT g_BossSigma;

// Clears only the phase frame, damage, defeat and hit-flash flags.
void Boss_ResetState(BOSS_STATE *boss);

// Clears a damage counter, then raises BOSS_EVENT_PHASE.
void Boss_ResetDamage(int16_t *damage, int16_t threshold);

// Returns the shot damage inside the box and adds it, times multiplier, to
// total, which wraps.
int16_t Boss_Hit(
    int16_t *total, int16_t left, int16_t top, int16_t width, int16_t height,
    int16_t multiplier, uint8_t bomb_frame_mask);

// Copies bank's slots 128..511 into target, borrowing their pixels, and
// imports the optional palette without showing it.
void Boss_SelectPatterns(
    PATTERN_BANK *target, const PATTERN_BANK *bank, const GFX_COLOR *palette);

// Draws the stationary two-row dialogue border using cached startup patterns.
void Boss_DrawBorder(const PATTERN_BANK *patterns);

// Draws the summon scene from patterns 128..191.
void Boss_DrawSummon(const PATTERN_BANK *patterns);

// Draws the body's hit flash from 48-pixel masks, ignoring clipping.
void Boss_DrawFlash(
    const PATTERN_BANK *patterns, int16_t sprite, ENTITY_POINT position,
    uint8_t parts, uint8_t height);

// Draws explosion frame 0..57; other frames draw nothing. Frame 0 ignores
// horizontal clipping.
void Boss_DrawExplosion(
    const PATTERN_BANK *patterns, uint8_t angle, int16_t center_x,
    int16_t center_y, int16_t frame);

// Initializes the boss state and every landed boss, once per MAIN process.
void Boss_InitFight(void);

// Starts the stage's boss, bound to fight until Boss_EndFight returns true.
// Returns true at once when the stage's boss hasn't landed yet.
bool Boss_BeginFight(const BOSS_FIGHT *fight, const INPUT_SAMPLE *input);

// Invalidates the background under the stage's boss.
void Boss_InvalidateFight(uint8_t stage, bool reduce_effects);

// Runs one boss frame; finishes at once when the stage's boss hasn't landed.
BOSS_RESULT Boss_Update(const INPUT_SAMPLE *input);

// Runs any post-fight dialogue without awarding again; true when done.
bool Boss_EndFight(const INPUT_SAMPLE *input);

// Reports whether the stage has a landed midboss.
bool Boss_HasMidboss(uint8_t stage);

// Invalidates under the midboss; returns whether it is active.
bool Boss_InvalidateMidboss(uint8_t stage);

// Runs one midboss frame.
void Boss_UpdateMidboss(
    const PATTERN_BANK *patterns, uint8_t stage, uint8_t difficulty);

// Clears the dialogue, entrance, damage and phase state at stage entry.
void Boss_BeginStage(void);
