#pragma once

#include <stdint.h>

// Holds the counters and flags of the run being played (score, lives, bombs,
// power, graze, items, gauge, time orbs, night clock, rank and choices),
// read through g_Session and changed only through the verbs below.

// Names the playable characters. The solo shot type of a character is
// SHOT_TYPE_REIMU plus its value.
typedef enum {
    CHARACTER_REIMU = 0,
    CHARACTER_YUKARI = 1,
    CHARACTER_MARISA = 2,
    CHARACTER_ALICE = 3,
    CHARACTER_SAKUYA = 4,
    CHARACTER_REMILIA = 5,
    CHARACTER_YOUMU = 6,
    CHARACTER_YUYUKO = 7,
    CHARACTER_COUNT = 8,
} CHARACTER;

// Names the shot types: the four teams, then each character alone, the
// human of a team before its youkai. run.character holds them.
typedef enum {
    SHOT_TYPE_BARRIER_TEAM = 0,
    SHOT_TYPE_MAGIC_TEAM = 1,
    SHOT_TYPE_SCARLET_TEAM = 2,
    SHOT_TYPE_GHOST_TEAM = 3,
    SHOT_TYPE_REIMU = 4,
    SHOT_TYPE_YUKARI = 5,
    SHOT_TYPE_MARISA = 6,
    SHOT_TYPE_ALICE = 7,
    SHOT_TYPE_SAKUYA = 8,
    SHOT_TYPE_REMILIA = 9,
    SHOT_TYPE_YOUMU = 10,
    SHOT_TYPE_YUYUKO = 11,
    SHOT_TYPE_COUNT = 12,
} SHOT_TYPE_ID;

// Names the difficulties, as run.difficulty holds them.
typedef enum {
    DIFFICULTY_EASY = 0,
    DIFFICULTY_NORMAL = 1,
    DIFFICULTY_HARD = 2,
    DIFFICULTY_LUNATIC = 3,
    DIFFICULTY_EXTRA = 4,
    DIFFICULTY_PHANTASM = 5,
    DIFFICULTY_COUNT = 6,
} DIFFICULTY;

// Names the stage slots, as run.stage holds them.
typedef enum {
    STAGE_1 = 0,
    STAGE_2 = 1,
    STAGE_3 = 2,
    STAGE_4A = 3,
    STAGE_4B = 4,
    STAGE_5 = 5,
    STAGE_6A = 6,
    STAGE_6B = 7,
    STAGE_EXTRA = 8,
    STAGE_COUNT = 9,
} STAGE_NUMBER;

// Names the states of the Last Spell. A captured Last Spell stays
// SESSION_LAST_SPELL_CAPTURED until the next stage starts.
typedef enum : uint8_t {
    SESSION_LAST_SPELL_NONE = 0,
    SESSION_LAST_SPELL_RUNNING = 1,
    SESSION_LAST_SPELL_CAPTURED = 2,
} SESSION_LAST_SPELL;

// Names the zones of the gauge that Session_IsGaugeAt tests.
typedef enum {
    SESSION_GAUGE_LOW1, // at or below gauge.low1
    SESSION_GAUGE_LOW2, // at or below gauge.low2
    SESSION_GAUGE_HIGH1, // at or above gauge.high1
    SESSION_GAUGE_HIGH2, // at or above gauge.high2
} SESSION_GAUGE_LEVEL;

// The original keeps lives, bombs, power, deaths and bombs used as floats
// behind checksums against tampering; the port keeps the floats and every
// random number the checksums draw, and drops the checksums.
typedef struct {
    // Counts in units of ten points.
    struct {
        uint32_t value; // up to 999,999,999
        uint32_t shown; // counts up to value by step a frame
        uint32_t step;
        uint32_t high;
        uint8_t high_continues; // continues_used when high was last set
    } score;

    struct {
        float lives;
        float bombs;
        float power; // up to 128
        int32_t point_items; // this stage
        int32_t point_items_total;
        int32_t extends; // won by point items, -1 once none are left
        int32_t next_extend_items; // point_items_total of the next extend
        int8_t power_item_combo; // power items in a row at full power
        int32_t graze; // stops counting from 99999
        int32_t graze_total; // stops counting from 999999
        int32_t max_point_value; // the value of a point item at its best
    } player;

    // Moves from human (negative) to youkai (positive) between min and
    // max. The player's shot type sets the bounds and the zones.
    struct {
        int16_t value;
        int16_t min;
        int16_t max;
        int16_t low1;
        int16_t low2;
        int16_t high1;
        int16_t high2;
        // The stage's calcs outside dialogue, and those of them in the
        // far human and youkai zones, which the stage clear shows.
        int32_t frames;
        int32_t low_frames;
        int32_t high_frames;
    } gauge;

    struct {
        int32_t time_orbs; // this stage
        int32_t time_orbs_collected; // this stage, gains and losses
        int32_t time_orbs_needed; // the quota of the stage
        int8_t clock; // the steps of the night that have passed
    } night;

    struct {
        int32_t difficulty;
        uint8_t character; // a SHOT_TYPE_ID
        // Stays 0 but for a demo started from the title, which sets it to
        // the low bit of the replay's shot type.
        uint8_t shot_type;
        uint8_t shot_index; // character + shot_type
        int32_t stage; // a STAGE_NUMBER
        uint16_t rng_seed; // the gameplay seed when the stage started
        int32_t progress_frames; // frames played, which the result shows
        uint8_t start_lives; // a continue restores them
        int32_t max_continues;
        bool score_disabled; // slow mode: no score and no replay are saved
        bool in_practice;
        bool in_spell_card_practice;
        int16_t practice_spell_card; // the spell card practised
        bool in_demo;
        // The player has no life left: the continue menu is open, or opens
        // at the start of the next calc.
        bool out_of_lives;
        // A stage is open and neither the pause nor the continue menu is.
        // Only the gameplay scene writes it.
        bool playing;
        int32_t stage_frames; // the calcs that the stage has played
        bool in_replay;
        bool stage_cleared; // play reaches the stage by clearing the one before
        bool retried; // the game starts again from a retry
        bool game_cleared;
        // The ending dialogue that stage 5's clear picked: 0 leads to 6A,
        // any other to 6B.
        uint8_t clear_level;
        // The clear level that the replay being played was recorded with.
        uint8_t replay_clear_level;
    } run;

    // Moves between min and max in hundredths, through sub.
    struct {
        int32_t value;
        int32_t min;
        int32_t max;
        int32_t sub;
    } rank;

    struct {
        float deaths;
        float stage_deaths;
        float bombs_used;
        float stage_bombs_used;
        int32_t spell_cards_captured;
        uint8_t continues_used;
    } stats;

    // Mirrors the boss slots of the enemies and the bomb of the player,
    // for the modules that run below them.
    struct {
        bool boss; // a boss slot is set
        bool bomb; // the player's bomb runs
        // Holds the stage, the effects but those that always update, the
        // screen shakes and the popups while the player, hit in a spell
        // card, may still bomb.
        bool deathbomb_freeze;
        bool frozen; // time stops; set by ECL_FUNC_SET_FROZEN
        // Is set to SESSION_LAST_SPELL_RUNNING by opcode 176. Outside
        // SESSION_LAST_SPELL_NONE, the life and death callbacks of the
        // practised card keep their subroutines.
        SESSION_LAST_SPELL last_spell;
        // Lets the player's shots hit bosses[0] anywhere: set by opcode
        // 176 on stages 6A and 6B and for some practised cards.
        bool boss_hit_anywhere;
    } fight;
} SESSION;

extern const SESSION *const g_Session;

// Zeroes the session.
void Session_Reset(void);

// Replaces the session with state, as a replay stage starts it.
void Session_Restore(const SESSION *state);

// Starts a new game's counters: sets the start lives from lives (2 from
// Extra, 8 in practice) and score_disabled, zeroes the power item combo
// and the gauge, and sets the clock to 6 on the Extra stage, else to 0.
void Session_StartGame(uint8_t lives, bool slowdown);

// Zeroes the score, the frames, the continues and the totals, sets the
// high score to 100000, the point item value by difficulty and the first
// extend at 100 point items, or at 200 from Extra. From Extra and in
// practice, clears score_disabled.
void Session_ResetScore(void);

// Sets the rank and its bounds for the difficulty.
void Session_ResetRank(void);

// Zeroes the deaths, the bombs used and the spell cards captured, with
// the random numbers of the checksum update after the deaths and after
// the bombs.
void Session_ResetStats(void);

// Zeroes the stage's deaths and bombs used, with the random numbers of
// the checksum update after each.
void Session_ResetStageStats(void);

// Sets the bounds and zones of the gauge for the shot type: 10000 to each
// side, 5000 on the human side for the Ghost Team, 5000 to each side for
// Youmu alone, and 2000 on the far side for any other character alone.
void Session_SetUpGauge(void);

// Sets shot_index from the character and the shot type.
void Session_UpdateShotIndex(void);

// Starts the stage: when the one before was cleared, shows the whole
// score; zeroes the sub rank, the stage's point items and graze; ends the
// Last Spell and the shots' hits anywhere; zeroes the time orbs and sets
// their quota for the stage and difficulty, 10 from Extra, or 0 in spell
// card practice. Session_AdvanceStage moves the stage on.
void Session_StartStage(void);

// Zeroes the score value, which counts back up to the shown score, and
// clears game_cleared.
void Session_PrepareStage(void);

// Moves the stage on after a clear: stage 3 leads to 4A or 4B by the
// team, both lead to 5, 5 leads to 6B when clear_level is set and to 6A
// otherwise, and 6A leads to 6B. 6B and Extra stay.
void Session_AdvanceStage(void);

// Counts the shown score toward the value and keeps the high score with
// its continues. Runs once a gameplay frame.
void Session_CountScore(void);

// Caps the score at 999,999,999 tens and shows it in full.
void Session_EndScore(void);

// Continues the game: counts the continue into the shown and real score
// and restores the start lives and the given bombs with no power, graze
// or point items and the first extend, with the checksum update after the
// lives and after the power. The bombs come from the player's shot type.
void Session_Continue(float bombs);

// Adds points to the score, which counts tens, and drops the remainder.
void Session_AddScore(int32_t points);

// Shows the whole score at once.
void Session_ShowScore(void);

// Sets the high score the run plays against and the continues of that
// score.
void Session_SetHighScore(uint32_t high, uint8_t continues);

// Each adds to its count, then draws two random numbers as the original's
// checksum update does. The deaths and bombs used also count for the
// stage.
void Session_AddLives(int32_t lives);
void Session_AddBombs(int32_t bombs);
void Session_AddPower(int32_t power);
void Session_AddDeaths(int32_t deaths);
void Session_AddBombsUsed(int32_t bombs);

// Each sets its count without the checksum update, which the caller
// draws with Session_DrawChecksumKeys.
void Session_SetLives(float lives);
void Session_SetBombs(float bombs);
void Session_SetPower(float power);

// Draws the two random numbers of the original's checksum update, which
// follows each direct change to lives, bombs or power.
void Session_DrawChecksumKeys(void);

// Draws the eight random numbers of the original's life checksum keys,
// which a killing hit makes before the death.
void Session_DrawLifeChecksumKeys(void);

void Session_SetRank(int32_t rank);

// Adds amount hundredths to the rank, up to rank.max.
void Session_AddRank(int32_t amount);

// Takes amount hundredths from the rank, down to rank.min.
void Session_SubRank(int32_t amount);

// Adds amount to the gauge, kept between gauge.min and gauge.max. While
// the player's bomb runs, only a forced add changes it. The sum wraps to
// 16 bits before the bounds apply, as in the original.
void Session_AddGauge(int32_t amount, bool force);

void Session_SetGauge(int16_t value);

// Returns whether the gauge is in the zone.
bool Session_IsGaugeAt(SESSION_GAUGE_LEVEL level);

// Counts a calc of the stage outside dialogue in gauge.frames, and in
// low_frames or high_frames when the gauge is in a far zone.
void Session_CountGaugeFrame(void);

// Adds amount time orbs, then draws two random numbers as the checksum
// update does. A loss of more than there are clears them without the
// draws. A gain also raises the point item value by 10 for each two
// orbs, with the odd one counted when time_orbs_collected is odd.
void Session_AddTimeOrbs(int32_t amount);

// Moves the night clock on by amount steps.
void Session_AddClock(int8_t amount);

// Returns the steps that clearing the stage moves the clock on: 1, or 2
// below the time orb quota, through stage 5; 0 for 6A and 6B; 4 for
// Extra.
int32_t Session_GetClockStep(void);

// Returns whether the load of stage waits for a press of shoot or confirm
// after a stage clear without one, as the original's game manager holds
// the loading thread at its end for every stage but 6A, 6B and Extra.
bool Session_LoadWaitsForPress(STAGE_NUMBER stage);

// Returns whether the shot type is a human alone or a youkai alone.
bool Session_IsSoloHuman(void);
bool Session_IsSoloYoukai(void);

void Session_SetPowerItemCombo(int8_t combo);

// Counts a point item for the stage and the game.
void Session_AddPointItem(void);

// Counts count grazes for the stage and the game. Each count stops once
// it reaches its cap, which the last add may pass.
void Session_AddGraze(int32_t count);

// Sets the point items total that wins the next extend.
void Session_SetNextExtend(int32_t items);

// Counts an extend won by point items.
void Session_AddExtend(void);

// Stops all further extends.
void Session_EndExtends(void);

void Session_AddSpellCardCapture(void);
void Session_AddMaxPointValue(int32_t amount);
void Session_AddProgressFrames(int32_t frames);

void Session_SetDifficulty(int32_t difficulty);
void Session_SetCharacter(uint8_t character);
void Session_SetShotType(uint8_t shot_type);
void Session_SetShotIndex(uint8_t shot_index);
void Session_SetStage(int32_t stage);
void Session_SetRngSeed(uint16_t seed);
void Session_SetMaxContinues(int32_t continues);
void Session_SetScoreDisabled(bool disabled);
void Session_SetPractice(bool in_practice);
void Session_SetSpellCardPractice(bool in_spell_card_practice);

// Sets the spell card practised, or -1 for none. The card stays when the
// practice stops, and the spell card practice opens its list on it.
void Session_SetPracticeSpellCard(int16_t card);
void Session_SetReplay(bool in_replay);
void Session_SetDemo(bool in_demo);
void Session_SetOutOfLives(bool out_of_lives);
void Session_SetPlaying(bool playing);
void Session_SetStageFrames(int32_t frames);

// Records whether play reaches the stage that ends or begins by clearing
// the one before.
void Session_SetStageCleared(bool cleared);

// Records whether the stage that ends or begins starts the game again
// from a retry.
void Session_SetRetried(bool retried);
void Session_MarkCleared(void);

// Sets the clear level, from 0 to 3; higher bits are dropped.
void Session_SetClearLevel(uint8_t level);

void Session_SetBoss(bool boss);
void Session_SetBomb(bool bomb);
void Session_SetDeathbombFreeze(bool freeze);
void Session_SetFrozen(bool frozen);
void Session_SetLastSpell(SESSION_LAST_SPELL last_spell);
void Session_SetBossHitAnywhere(bool anywhere);
