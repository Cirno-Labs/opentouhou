#pragma once

// Preserves the resident handoffs between OP, MAIN and MAINE. Stage changes
// keep the current process generator; program changes reinitialize it.

#include "th04/settings.h"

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

void Session_Init(SESSION *session, const SETTINGS *settings);
void Session_ApplyOptions(SESSION *session, const SETTINGS *settings);
void Session_AdvanceMenuSeed(SESSION *session);
void Session_MarkLogoShown(SESSION *session);
void Session_CompleteStartup(SESSION *session, uint32_t seed, bool logo_shown);

// Publishes selection's stage and credit resources while OP stays active.
// Preserves the previous shot, demo state and process generator.
void Session_PrepareSelection(SESSION *session, bool extra);

// Publishes the selected loadout before selection's final fade.
void Session_ChooseSelection(
    SESSION *session, CHARACTER character, SHOT_TYPE shot);
void Session_BeginNormal(SESSION *session, CHARACTER character, SHOT_TYPE shot);
void Session_BeginExtra(SESSION *session, CHARACTER character, SHOT_TYPE shot);

// Publishes the next demo's resource stage before entering MAIN. MAIN's
// stage stays zero until Session_InitDemo runs after gameplay setup.
void Session_PrepareDemo(SESSION *session);
void Session_BeginDemo(SESSION *session);
void Session_InitGameplay(SESSION *session);
void Session_InitDemo(SESSION *session);
void Session_SetResources(SESSION *session, uint8_t lives, uint8_t bombs);
void Session_RecordPlayerStatistics(
    SESSION *session, uint8_t misses, uint8_t bombs);
void Session_AddGraze(SESSION *session, uint16_t amount);
void Session_AdvanceStage(SESSION *session);
void Session_SetResourceStage(SESSION *session, STAGE stage);
void Session_PrepareScore(SESSION *session);

// Publishes the ending route before MAIN's fade, without replacing MAIN.
void Session_PrepareEnding(SESSION *session, END_SEQUENCE sequence);
void Session_PrepareExtra(SESSION *session);

// Publishes the completed run and replaces MAIN with MAINE.
void Session_EndGameplay(
    SESSION *session, const RUN_STATISTICS *statistics, END_SEQUENCE sequence);
void Session_ReturnToOpening(
    SESSION *session, const RUN_STATISTICS *statistics);

// Seeds the verdict when it begins, not when MAINE begins. Score-only
// and Extra registration use MAINE's initial process seed until then.
void Session_BeginVerdict(SESSION *session);
void Session_CompleteVerdict(SESSION *session, uint16_t stage_frames);
void Session_EndEnding(SESSION *session);
void Session_EndOpening(SESSION *session);
