#pragma once

// Preserves the resident handoffs between OP, MAIN and MAINE. Stage changes
// keep the current process generator; program changes reinitialize it.

#include "th04/settings.h"

// Raised once the startup assets load, before the first scene; data is the
// SESSION, which a subscriber may change.
#define PROGRAM_EVENT_START "program/start"

typedef enum {
    PROGRAM_OPENING,
    PROGRAM_MAIN,
    PROGRAM_ENDING,
    PROGRAM_EXITED,
} PROGRAM_KIND;

typedef enum {
    CHARACTER_REIMU,
    CHARACTER_MARISA,
    CHARACTER_COUNT,
} CHARACTER;

typedef enum {
    SHOT_A,
    SHOT_B,
    SHOT_COUNT,
} SHOT_TYPE;

typedef enum {
    STAGE_ONE,
    STAGE_TWO,
    STAGE_THREE,
    STAGE_FOUR,
    STAGE_FIVE,
    STAGE_SIX,
    STAGE_EXTRA,
} STAGE;

typedef enum {
    END_SEQUENCE_SCORE = 0x00,
    END_SEQUENCE_IN_GAME = 0x37,
    END_SEQUENCE_EXTRA = 0xfd,
    END_SEQUENCE_BAD = 0xfe,
    END_SEQUENCE_GOOD = 0xff,
} END_SEQUENCE;

typedef struct {
    uint8_t score[8];
    uint16_t stage_frames;
    uint16_t items_spawned;
    uint16_t items_collected;
    uint16_t point_items_collected;
    uint16_t max_point_items_collected;
    uint16_t enemies_gone;
    uint16_t enemies_killed;
    uint32_t slow_frames;
    uint32_t frames;
} RUN_STATISTICS;

typedef struct {
    SETTINGS options;
    PROGRAM_KIND program;
    CHARACTER character;
    SHOT_TYPE shot;
    STAGE stage;
    STAGE resource_stage;
    STAGE demo_stage;
    uint8_t stage_character;
    uint8_t lives;
    uint8_t bombs;
    uint8_t credit_lives;
    uint8_t credit_bombs;
    uint16_t graze;
    uint8_t misses;
    uint8_t bombs_used;
    uint8_t demo;
    uint32_t seed;
    uint8_t score[8];
    END_SEQUENCE end_sequence;
    uint8_t ending_type;
    RUN_STATISTICS statistics;
    bool logo_shown;
    bool demo_prepared;
} SESSION;

// The session, which only the Session_* verbs change.
extern const SESSION *const g_Session;

void Session_Init(const SETTINGS *settings);

// Raises PROGRAM_EVENT_START with the session.
void Session_Announce(void);

void Session_ApplyOptions(const SETTINGS *settings);
void Session_AdvanceMenuSeed(void);
void Session_MarkLogoShown(void);
void Session_CompleteStartup(uint32_t seed, bool logo_shown);

// Publishes selection's stage and credit resources while OP stays active.
// Preserves the previous shot, demo state and process generator.
void Session_PrepareSelection(bool extra);

// Publishes the selected loadout before selection's final fade.
void Session_ChooseSelection(CHARACTER character, SHOT_TYPE shot);
void Session_BeginNormal(CHARACTER character, SHOT_TYPE shot);
void Session_BeginExtra(CHARACTER character, SHOT_TYPE shot);

// Publishes the next demo's resource stage before entering MAIN. MAIN's
// stage stays zero until Session_InitDemo runs after gameplay setup.
void Session_PrepareDemo(void);
void Session_BeginDemo(void);
void Session_InitGameplay(void);
void Session_InitDemo(void);
void Session_SetResources(uint8_t lives, uint8_t bombs);
void Session_RecordPlayerStatistics(uint8_t misses, uint8_t bombs);
void Session_AddGraze(uint16_t amount);
void Session_AdvanceStage(void);
void Session_SetResourceStage(STAGE stage);
void Session_PrepareScore(void);

// Publishes the ending route before MAIN's fade, without replacing MAIN.
void Session_PrepareEnding(END_SEQUENCE sequence);
void Session_PrepareExtra(void);

// Publishes the completed run and replaces MAIN with MAINE.
void Session_EndGameplay(
    const RUN_STATISTICS *statistics, END_SEQUENCE sequence);
void Session_ReturnToOpening(const RUN_STATISTICS *statistics);

// Seeds the verdict when it begins, not when MAINE begins. Score-only
// and Extra registration use MAINE's initial process seed until then.
void Session_BeginVerdict(void);
void Session_CompleteVerdict(uint16_t stage_frames);
void Session_EndEnding(void);
void Session_EndOpening(void);
