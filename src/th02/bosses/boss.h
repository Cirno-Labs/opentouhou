#pragma once

#include "th02/assets/loaders/sprites.h"
#include "th02/dialogue.h"
#include "th02/display/palette.h"
#include "th02/display/patterns.h"
#include "th02/input.h"
#include "th02/playfield.h"
#include "th02/session.h"
#include "th02/wait.h"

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

// Raised when a boss phase starts, after the damage counter is cleared; data
// is a BOSS_PHASE_EVENT whose damage subscribers may set.
#define BOSS_EVENT_PHASE "boss/phase"

// Holds the damage counter, which a subscriber may change, and the smallest
// damage that defeats the boss or advances its phase.
typedef struct {
    int16_t *damage;
    int16_t threshold;
} BOSS_PHASE_EVENT;

// The banks and the session that one fight runs with, from Boss_BeginFight
// to its Boss_EndFight.
typedef struct {
    PATTERN_BANK *patterns;
    const BOSS_ASSETS *assets;
    SESSION *session;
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

// One stage's common talk flow. With place set, the pre-fight dialogue
// opens with the stage's intro box, places the boss, draws its reveal in a
// white fade and continues the script; without, it runs the script alone.
// The talk's keys go to the stage after each update.
typedef struct {
    // One-time setup before the first box of the pre-fight dialogue runs
    // (Meira forces her entrance sprite here).
    void (*prepare)(BOSS_STATE *boss);
    void (*place)(BOSS_STATE *boss);
    // Draws the reveal; required with place.
    void (*draw_scene)(const BOSS_STATE *boss, const PATTERN_BANK *patterns);
    // Swaps in a boss's own combat bank before its reveal (Sigma, from the
    // extra background phase below); bank is the boss's own bank selector,
    // meaningless to a boss that ignores it.
    void (*select_patterns)(
        PATTERN_BANK *patterns, const BOSS_ASSETS *assets, int bank);
    // Disables the tile background and selects patterns before the intro
    // box (Sigma's bare white room); requires place.
    bool extra_background;
    BOSS_TALK_MUSIC music;
} BOSS_TALK_HOOKS;

// A boss's own pre- and post-fight dialogue, run instead of the common
// flow. The keys go to the stage after each update, as in the common flow.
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
    // Starts the fight after the pre-fight dialogue; places the boss itself
    // when the stage has no dialogue text.
    void (*begin)(BOSS_STATE *boss, const BOSS_FIGHT *fight);
    void (*invalidate)(BOSS_STATE *boss, bool reduce_effects);
    BOSS_RESULT (*update)(BOSS_STATE *boss, const BOSS_FIGHT *fight);
    // Runs the boss's mid-fight dialogue (Mima's form change) while its
    // update returns BOSS_WAIT, and returns the fight's result instead.
    BOSS_RESULT (*transition)(
        BOSS_TALK *talk, BOSS_STATE *boss, const BOSS_FIGHT *fight,
        const INPUT_SAMPLE *input);
    // Whether a fight ends with the shared post-battle dialogue.
    bool post_dialogue;
    // Optional midboss operations, nullptr when the stage has none.
    bool (*midboss_invalidate)(BOSS_STATE *boss);
    void (*midboss_update)(
        BOSS_STATE *boss, const PATTERN_BANK *patterns, uint8_t rank);
    BOSS_TALK_HOOKS talk;
    // Replaces talk when set.
    const BOSS_TALK_CUSTOM *custom_talk;
} BOSS_STRATEGY;

// Stage 1's boss: a sweep-and-fire pattern, then a pillar barrage; shares
// her sprite bank with the stage 1 midboss.
extern const BOSS_STRATEGY g_BossRika;

// Stage 2's boss: four opening sweeps, a trailing-flower pattern, then a
// closing burst; shares her sprite bank with the stage 2 midboss.
extern const BOSS_STRATEGY g_BossMeira;

// Stage 3's boss: four elemental stones circling and firing in turn, then
// a closing joint attack; has no stage 3 midboss of its own.
extern const BOSS_STRATEGY g_BossStones;

// Stage 4's boss: a bit-circling witch whose pre-fight dialogue reveals
// Mima alongside her; has her own stage 4 midboss.
extern const BOSS_STRATEGY g_BossMarisa;

// Stage 5's boss: four forms separated by a scripted change, then a final
// attack after a losing continue or the true ending's form change.
extern const BOSS_STRATEGY g_BossMima;

// Stage 6's boss: a bare white room with a four-phase circling attack and
// her own stage 6 midboss tiles.
extern const BOSS_STRATEGY g_BossSigma;

// Clears only the phase frame, damage, defeat and hit-flash flags.
void Boss_ResetState(BOSS_STATE *boss);

// Clears a damage counter, then raises BOSS_EVENT_PHASE.
void Boss_ResetDamage(int16_t *damage, int16_t threshold);

// Returns the shot damage inside the box and adds it times multiplier to
// total, wrapping to a signed word.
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

// Draws explosion frame 0..57; others draw nothing. Frame zero's side
// clearing ignores X clipping, as retail does.
void Boss_DrawExplosion(
    const PATTERN_BANK *patterns, uint8_t angle, int16_t center_x,
    int16_t center_y, int16_t frame);

// Returns the live boss's damage counter.
int16_t Boss_GetDamage(void);

// Initializes the boss state and every landed boss, once per MAIN process.
void Boss_InitFight(void);

// Starts the stage's boss with fight, which stays bound until
// Boss_EndFight returns true. Returns true at once when the stage's boss
// hasn't landed yet.
bool Boss_BeginFight(const BOSS_FIGHT *fight, const INPUT_SAMPLE *input);

// Invalidates the background under the stage's boss.
void Boss_InvalidateFight(uint8_t stage, bool reduce_effects);

// Runs one boss frame; WAIT suspends the stage until the boss resumes.
// Finishes at once when the stage's boss hasn't landed yet.
BOSS_RESULT Boss_Update(const INPUT_SAMPLE *input);

// Runs the post-fight dialogue, if any, without awarding again; returns
// true when done.
bool Boss_EndFight(const INPUT_SAMPLE *input);

// Reports whether the stage has a landed midboss.
bool Boss_HasMidboss(uint8_t stage);

// Invalidates the background under the midboss; returns whether it is
// active.
bool Boss_InvalidateMidboss(uint8_t stage);

// Runs one midboss frame.
void Boss_UpdateMidboss(
    const PATTERN_BANK *patterns, uint8_t stage, uint8_t rank);

// Clears the dialogue cursors, the entrance state and the damage, phase and
// defeat state at stage entry.
void Boss_BeginStage(void);
