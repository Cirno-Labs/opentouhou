#pragma once

// Holds the counters and flags of the run being played: score, lives,
// bombs, power, graze, point items, cherry, rank and the run's choices.
// Other modules read them through g_Session and change them only through
// the verbs below. The original keeps lives, bombs, power, deaths and
// bombs used as floats behind checksums against tampering; the port keeps
// the floats and every random number the checksums draw, and drops the
// checksums.

#include <stdint.h>

// Names the playable characters, as run.character holds them.
typedef enum {
    CHARACTER_REIMU = 0,
    CHARACTER_MARISA = 1,
    CHARACTER_SAKUYA = 2,
    CHARACTER_COUNT = 3,
} CHARACTER;

// Names the two shot types of each character, as run.shot_type holds them.
typedef enum {
    SHOT_TYPE_A = 0,
    SHOT_TYPE_B = 1,
    SHOT_TYPE_COUNT = 2,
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

// Names the stages, as run.stage holds them.
typedef enum {
    STAGE_1 = 1,
    STAGE_2 = 2,
    STAGE_3 = 3,
    STAGE_4 = 4,
    STAGE_5 = 5,
    STAGE_6 = 6,
    STAGE_EXTRA = 7,
    STAGE_PHANTASM = 8,
} STAGE_NUMBER;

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
        int8_t power_item_combo; // power items in a row at full power, up to 30
        int32_t graze; // up to 9999
        int32_t graze_total; // up to 999999
    } player;

    // Counts the cherry points.
    struct {
        int32_t value; // up to max
        int32_t max;
        int32_t plus; // fills toward the Supernatural Border, up to 50000
        int32_t offset; // added to value, max and plus against tampering
    } cherry;

    struct {
        int32_t difficulty; // 0 to 3, 4 for Extra, 5 for Phantasm
        uint8_t character;
        uint8_t shot_type;
        uint8_t shot_index; // character * 2 + shot_type
        int32_t stage; // 1 to 6, 7 for Extra, 8 for Phantasm
        uint16_t rng_seed; // the gameplay seed when the stage started
        int32_t progress_frames; // frames played, which the result shows
        uint8_t start_lives; // a continue restores them
        int32_t max_continues;
        bool score_disabled; // slow mode: no score and no replay are saved
        bool in_practice;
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
        float bombs_used;
        int32_t spell_cards_captured;
        uint8_t continues_used;
    } stats;

    // Mirrors the boss slots and the spell card of the enemies, for the
    // modules that run below them.
    struct {
        bool boss; // a boss slot is set
        bool spell_card; // a spell card runs, timed out or not
    } fight;
} SESSION;

extern const SESSION *const g_Session;

// Zeroes the session.
void Session_Reset(void);

// Replaces the session with state, as a replay stage starts it.
void Session_Restore(const SESSION *state);

// Starts a new game's counters: sets the cherry offset, the start lives
// from lives (2 from Extra, 8 in practice) and score_disabled, and zeroes
// the power item combo with the cherry and its plus at the offset.
void Session_StartGame(int32_t cherry_offset, uint8_t lives, bool slowdown);

// Zeroes the score, the frames, the continues and the totals, sets the
// high score to 100000 and the first extend at 50 point items, or at 200
// from Extra, which also clears score_disabled.
void Session_ResetScore(void);

// Sets the rank and its bounds for the difficulty.
void Session_ResetRank(void);

// Zeroes the deaths, the bombs used and the spell cards captured, with
// the random numbers of the checksum update after each float.
void Session_ResetStats(void);

// Sets the cherry maximum for the difficulty and, from Extra, the cherry.
// In practice, raises the maximum by the stage and fills the cherry.
void Session_SetUpCherry(void);

// Sets shot_index from the character and the shot type.
void Session_UpdateShotIndex(void);

// Starts the next stage: when the one before was cleared, shows the
// whole score; zeroes the sub rank, the stage's point items and graze;
// advances the stage.
void Session_StartStage(void);

// Zeroes the score value, which counts back up to the shown score, and
// clears game_cleared.
void Session_PrepareStage(void);

// Counts the shown score toward the value and keeps the high score with
// its continues. Runs once a gameplay frame.
void Session_CountScore(void);

// Caps the score at 999,999,999 tens and shows it in full.
void Session_EndScore(void);

// Continues the game: counts the continue into the shown and real score
// and restores the start lives and the given bombs with no power, graze,
// point items, extends or cherry, with the checksum update after the
// lives and after the power. Unlike th06's, it takes the bombs: they come
// from the player's shot type, which the session does not know.
void Session_Continue(float bombs);

// Adds points to the score, which counts tens, and drops the remainder.
void Session_AddScore(int32_t points);

// Shows the whole score at once.
void Session_ShowScore(void);

// Sets the high score the run plays against. Unlike th06's, it also takes
// the continues of that score, which th07's score file keeps.
void Session_SetHighScore(uint32_t high, uint8_t continues);

// Each adds to its count, then draws two random numbers as the original's
// checksum update does.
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

void Session_SetPowerItemCombo(int8_t combo);

// Counts a point item for the stage and the game.
void Session_AddPointItem(void);

// Counts one graze for the stage and the game, up to their caps.
void Session_AddGraze(void);

// Sets the point items total that wins the next extend.
void Session_SetNextExtend(int32_t items);

// Counts an extend won by point items.
void Session_AddExtend(void);

// Stops all further extends.
void Session_EndExtends(void);

void Session_AddSpellCardCapture(void);
void Session_AddProgressFrames(int32_t frames);

// Adds amount to the cherry, up to its maximum, and returns the cherry
// before the add.
int32_t Session_AddCherry(int32_t amount);

// Adds amount to the plus, up to 50000, and returns whether it is full.
bool Session_FillBorder(int32_t amount);

// Raises the cherry maximum by amount, up to 9,999,990.
void Session_RaiseCherryMax(int32_t amount);

// Takes amount from the cherry, down to 0.
void Session_SubCherry(int32_t amount);

// Takes amount from the cherry with no floor, as a death or a boss's
// Border break does.
void Session_LoseCherry(int32_t amount);

// Sets the plus to plus, from 0 to 50000.
void Session_SetBorder(int32_t plus);

void Session_SetDifficulty(int32_t difficulty);
void Session_SetCharacter(uint8_t character);
void Session_SetShotType(uint8_t shot_type);
void Session_SetShotIndex(uint8_t shot_index);
void Session_SetStage(int32_t stage);
void Session_SetRngSeed(uint16_t seed);
void Session_SetMaxContinues(int32_t continues);
void Session_SetScoreDisabled(bool disabled);
void Session_SetPractice(bool in_practice);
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

void Session_SetBoss(bool boss);
void Session_SetSpellCard(bool spell_card);
