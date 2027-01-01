#pragma once

#include "th11/anm.h"
#include "th11/gui/msg.h"

#include "core/base/result.h"

// Runs the gameplay interface: the panel with its boss bar and captions,
// and the stage dialogue.

#define GUI_SLOT 5
#define GUI_LOGO_SLOT 27
#define GUI_LIVES_MAX 9
#define GUI_BOSS_LIVES_MAX 10
#define GUI_BOSS_SECTION_COUNT 4
#define GUI_BONUS_DIGITS 8

// Raised by the dialogue and the stage clear for gameplay and the scenes to
// act on; data is nullptr.
#define GUI_EVENT_MSG_START "gui/msg_start"
#define GUI_EVENT_STAGE_CLEAR_PLAYER "gui/stage_clear_player"
#define GUI_EVENT_NEXT_STAGE "gui/next_stage"
#define GUI_EVENT_CLEAR_MENU "gui/clear_menu"
#define GUI_EVENT_CONTINUE "gui/continue"
#define GUI_EVENT_CLEAR_FINISHED "gui/clear_finished"

// Names the bits of GUI's flags.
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

// Holds a mark on the boss bar.
typedef struct {
    float ratio;
    int32_t color;
} GUI_BOSS_SECTION;

// Names who speaks a dialogue line.
typedef enum {
    GUI_MSG_SIDE_PLAYER,
    GUI_MSG_SIDE_BOSS,
    GUI_MSG_SIDE_NARRATOR,
    GUI_MSG_SIDE_COUNT,
} GUI_MSG_SIDE;

// Holds the state of the running dialogue.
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

// Holds the state of the gameplay interface.
typedef struct {
    const VEC3 *player_pos;
    ANM_VM lives[GUI_LIVES_MAX];
    ANM_VM timer_digits[2];
    ANM_VM gauges[4];
    ANM_VM marker;
    ANM_ID bonus_digits[GUI_BONUS_DIGITS];
    ANM_ID caption;
    ANM_ID status;
    ANM_ID start_caption;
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
    // The replay that plays back is a stage practice.
    bool replay_practice;
    bool registered;
    GUI_MSG msg;
} GUI;

extern const GUI *const g_Gui;

// Loads front.anm and the stage of Gui_LoadStage, and adds the update
// element (priority 24) and two draw elements (priorities 57 and 42).
// Needs the ASCII file and the text file loaded. player_pos must outlive
// the interface. On failure, frees what it loaded.
RESULT Gui_Register(const VEC3 *player_pos);

// Ends the stage, removes the elements and the sprites of front.anm, and
// clears the interface. With keep_stage_resources, keeps the logo file
// for the next Gui_LoadStage.
void Gui_Remove(bool keep_stage_resources);

// Removes the stage's captions and dialogue, frees the dialogue file and
// marks the gauge for a reset. Frees the logo file too, so that the next
// Gui_LoadStage loads the next stage's. The elements stay, and the update
// runs again.
void Gui_EndStage(void);

// Removes the dialogue's sprites. Without keep_stage_resources, also frees
// the logo file and the dialogue file.
void Gui_ClearStageResources(bool keep_stage_resources);

// Loads the logo and the dialogue of g_Session's stage. Restarts the stage
// clock and shows the score without its climb. Reports failure while a
// dialogue runs.
RESULT Gui_LoadStage(void);

// Spawns the panel and the captions of a stage, and disables the elements.
// The stage logo shows unless skip_logo is set or a demo runs. On the run's
// first stage, new_run shows the difficulty at the top of the playfield. A
// zero stage_bonus on stage 1 outside a replay shows the opening caption.
void Gui_StartStage(bool skip_logo, bool new_run, int32_t stage_bonus);

// Enables or disables the update element and both draw elements.
void Gui_SetEnabled(bool enabled);

// Steps the interface for one frame, as its update element does.
void Gui_Update(void);

// Lets the score shown climb to the score a frame, which raises the high
// score and gives the extends.
void Gui_UpdateScore(void);

// Shows the boss bar.
void Gui_ShowBoss(void);

// Hides the boss bar.
void Gui_HideBoss(void);

// Hides the boss gauge, name and timer while blocked is set.
void Gui_SetBossBlocked(bool blocked);

// Shows life out of maximum on the boss bar. maximum must not be 0.
void Gui_ShowBossHealth(int32_t life, int32_t maximum);

// Shows the boss's remaining lives as stars, at most GUI_BOSS_LIVES_MAX.
void Gui_ShowBossLives(int32_t lives);

// Shows the boss timer, capped at 99.99 seconds.
void Gui_ShowBossSeconds(int32_t seconds, int32_t hundredths);

// Removes every mark from the boss bar.
void Gui_ClearBossSections(void);

// Sets mark index of the boss bar at ratio of its length, in color.
void Gui_ShowBossSection(int32_t index, float ratio, int32_t color);

// Shows the boss marker at x, in the phase that life_to_interrupt and
// spell_card pick. The marker shows whether or not the boss name does.
void Gui_ShowBossMarker(float x, int32_t life_to_interrupt, bool spell_card);

// Hides the boss marker.
void Gui_HideBossMarker(void);

// Sets the spell timer and the encoded best time. The next draw after
// present becomes false removes the spell time caption.
void Gui_SetSpellTime(bool present, int32_t frames, int32_t encoded_best);

// Sets whether the replay that plays back is a stage practice, whose
// stage clear opens the continue menu.
void Gui_SetReplayPractice(bool practice);

// Sets the ANM slot of the enemy file that the dialogue portraits use.
void Gui_SetEnemyAnmSlot(int32_t slot);

// Shows g_Session's lives and life fragments on the panel.
void Gui_RefreshLives(void);

// Shows the full power banner.
void Gui_ShowFullPowerBanner(void);

// Shows the high score banner.
void Gui_ShowHighScoreBanner(void);

// Shows the extend banner.
void Gui_ShowExtendBanner(void);

// Shows the stage clear caption.
void Gui_ShowStageClearCaption(void);

// Sends the caption interrupt 1, which ends it.
void Gui_EndCaption(void);

// Shows the spell card bonus caption with bonus, and the spell time.
void Gui_ShowSpellCardBonus(int32_t bonus);

// Shows the spell card failed caption.
void Gui_ShowSpellFailedPopup(void);

// Shows the stage clear result, adds the stage bonus to the score and
// restarts the transition timer.
void Gui_BeginStageClear(void);

// Sends both stage clear captions interrupt 1, which ends them, and
// restarts the transition timer.
void Gui_EndStageClear(void);

// Advances the stage clear's timer by one frame, as Gui_Update does, for
// the calc in which the original loads the next stage.
void Gui_TickStageClear(void);

// Runs Gui_Update for the calc in which the original loads a next stage,
// then sets the HUD's timer back to zero.
void Gui_UpdateLoading(void);

// Returns whether the stage clear result still holds the next stage back,
// as it does for its first 120 frames.
bool Gui_IsStageClearHeld(void);

// Starts dialogue script index, as Gui_BeginMsg does.
RESULT Gui_StartMsg(int32_t index);

// Returns whether a dialogue script runs.
bool Gui_IsMsgRunning(void);

// Returns whether the final stage's clear has begun the ending.
bool Gui_IsEnding(void);

// Returns 1 in the frame after the dialogue releases the stage's timeline,
// and 0 otherwise.
int32_t Gui_GetMsgDelay(void);

// Makes progress the hints' base. The hint clock restarts only when the
// base changes.
void Gui_SetProgress(int32_t progress);

// Shows g_Session's score at once, without its climb, and keeps it as the
// high score when it is higher.
void Gui_CommitScore(void);
