#pragma once

#include "th11/anm.h"
#include "th11/gui/msg.h"

#include "core/base/result.h"

// Owns the gameplay panel, boss presentation and stage dialogue.
// Borrows the player's position and loaded common animation files.

#define GUI_SLOT 5
#define GUI_LOGO_SLOT 27
#define GUI_LIVES_MAX 9
#define GUI_BOSS_LIVES_MAX 10
#define GUI_BOSS_SECTION_COUNT 4
#define GUI_BONUS_DIGITS 8

// Raises synchronous events with nullptr data for gameplay and scene changes.
#define GUI_EVENT_MSG_START "gui/msg_start"
#define GUI_EVENT_STAGE_CLEAR_PLAYER "gui/stage_clear_player"
#define GUI_EVENT_NEXT_STAGE "gui/next_stage"
#define GUI_EVENT_CLEAR_MENU "gui/clear_menu"
#define GUI_EVENT_CONTINUE "gui/continue"
#define GUI_EVENT_CLEAR_FINISHED "gui/clear_finished"

typedef enum : uint32_t {
    GUI_FLAG_GAUGE_DIMMED = 1,
    GUI_FLAG_MARKER_PHASE_1 = 2,
    GUI_FLAG_MARKER_PHASE_2 = 4,
    GUI_FLAG_BOSS_DIMMED = 8,
    GUI_FLAG_ENDING = 0x10,
    GUI_FLAG_NO_EXTENDS = 0x20,
    GUI_FLAG_GAUGE_100 = 0x40,
    GUI_FLAG_GAUGE_110 = 0x80,
    GUI_FLAG_GAUGE_RESET = 0x100,
    GUI_FLAG_STAGE_CLEAR = 0x200,
} GUI_FLAG;

typedef struct {
    float ratio;
    int32_t color;
} GUI_BOSS_SECTION;

typedef enum {
    GUI_MSG_SIDE_PLAYER,
    GUI_MSG_SIDE_BOSS,
    GUI_MSG_SIDE_NARRATOR,
    GUI_MSG_SIDE_COUNT,
} GUI_MSG_SIDE;

typedef struct {
    GUI_MSG_FILE file;
    const GUI_MSG_SCRIPT *script;
    int32_t index;
    int32_t pc;
    FRAME_TIMER elapsed;
    FRAME_TIMER timer;
    FRAME_TIMER wait;
    ANM_ID player;
    ANM_ID opponent;
    ANM_ID panel;
    ANM_ID lines[2];
    ANM_ID annotations[2];
    ANM_ID boss_title;
    VEC3 positions[GUI_MSG_SIDE_COUNT];
    int32_t delay;
    uint32_t flags;
    int32_t line;
    bool initialized;
    GUI_MSG_SIDE speaker;
    uint32_t colors[GUI_MSG_SIDE_COUNT];
} GUI_MSG;

typedef struct {
    const VEC3 *player_pos;
    ANM_VM lives[GUI_LIVES_MAX];
    ANM_VM timer_digits[2];
    ANM_VM gauges[4];
    ANM_VM marker;
    ANM_ID bonus_digits[GUI_BONUS_DIGITS];
    ANM_ID caption;
    ANM_ID status;
    ANM_ID replay_caption;
    ANM_ID difficulty_caption;
    ANM_ID clear_caption;
    ANM_ID transition_caption;
    ANM_ID spell_time_caption;
    bool spell_time_shown;
    ANM_ID frame;
    FRAME_TIMER timer;
    FRAME_TIMER transition;
    int32_t displayed_score;
    int32_t score_velocity;
    uint32_t flags;
    struct {
        bool present;
        bool blocked;
        int32_t life;
        int32_t maximum;
        float target;
        float gauge;
        int32_t lives;
        GUI_BOSS_SECTION sections[GUI_BOSS_SECTION_COUNT];
        int32_t seconds;
        int32_t hundredths;
        int32_t previous_seconds;
        ANM_ID name;
        ANM_ID stars[GUI_BOSS_LIVES_MAX];
        struct {
            bool shown;
            float x;
            int32_t life_to_interrupt;
            bool spell_card;
        } marker;
    } boss;
    struct {
        bool present;
        int32_t frames;
        int32_t encoded_best;
    } spell;
    int32_t clear_bonus;
    int32_t clear_frames;
    int32_t enemy_anm_slot;
    bool replay_cleared;
    bool registered;
    GUI_MSG msg;
} GUI;

extern const GUI *const g_Gui;

// Loads cached front/logo and route MSG, borrows player_pos and common
// ASCII/text files, then registers calc24 and draw57/42. Fails cleanly.
RESULT Gui_Register(const VEC3 *player_pos);

// Performs the full prepass and removal. A keep request transfers the stage
// MSG into the reuse cache and retains its logo. Nonkeep also frees the cache.
void Gui_Remove(bool keep_stage_resources);

// Releases stage presentation, retains the callbacks,
// enables calculation and marks the gauge for reset.
void Gui_EndStage(bool keep_stage_resources);

// Releases just dialogue, logo and MSG resources; keeps callback state.
void Gui_ClearStageResources(bool keep_stage_resources);

// Loads or takes the preserved stage resources and resets the HUD clock and
// displayed score. Requires Session's selected route and fails while a
// dialogue runs; end the prior stage before replacing its resources.
RESULT Gui_LoadStage(void);

// Initializes the panel and pauses its calculation and drawing callbacks.
// Selects the logo, replay caption and stage bonus from the arguments.
void Gui_StartStage(
    bool skip_logo, bool show_replay_caption, int32_t stage_bonus);
void Gui_SetEnabled(bool enabled);

// Steps the full HUD. The registered calc callback calls it.
void Gui_Update(void);

// Separately advances score display and high score, as gameplay's calc does.
void Gui_UpdateScore(void);

// Updates boss presence, health, remaining lives and countdown display.
void Gui_ShowBoss(void);
void Gui_HideBoss(void);
void Gui_SetBossBlocked(bool blocked);
void Gui_ShowBossHealth(int32_t life, int32_t maximum);
void Gui_ShowBossLives(int32_t lives);
void Gui_ShowBossSeconds(int32_t seconds, int32_t hundredths);
void Gui_ClearBossSections(void);
void Gui_ShowBossSection(int32_t index, float ratio, int32_t color);

// Shows the boss marker at x and selects its phase from life_to_interrupt
// and spell_card, independently of the boss name's visibility.
void Gui_ShowBossMarker(float x, int32_t life_to_interrupt, bool spell_card);
void Gui_HideBossMarker(void);

// Updates the spell timer and encoded best time. Removes the caption when
// drawing after present becomes false.
void Gui_SetSpellTime(bool present, int32_t frames, int32_t encoded_best);

// Sets whether replay playback has cleared the game.
void Gui_SetReplayClear(bool cleared);

// Selects the ECL animation slot for dialogue portraits.
void Gui_SetEnemyAnmSlot(int32_t slot);

void Gui_RefreshLives(void);
void Gui_ShowFullPowerBanner(void);
void Gui_ShowHighScoreBanner(void);
void Gui_ShowExtendBanner(void);
void Gui_ShowStageClearCaption(void);

// Signals the retained reward message to leave.
void Gui_EndCaption(void);
void Gui_ShowSpellCardBonus(int32_t bonus);
void Gui_ShowSpellFailedPopup(void);

// Starts the result animation, adds the stage/life score bonus and holds the
// gameplay transition while its separate timer runs.
void Gui_BeginStageClear(void);

// Signals both result animations to leave, retains their IDs and resets
// the transition timer.
void Gui_EndStageClear(void);

RESULT Gui_StartMsg(int32_t index);
bool Gui_IsMsgRunning(void);
int32_t Gui_GetMsgDelay(void);

// Changes the hint base and resets its clock only when the base changes.
void Gui_SetProgress(int32_t progress);

// Commits the current score immediately, preserving the score animation and
// tag.
void Gui_CommitScore(void);
