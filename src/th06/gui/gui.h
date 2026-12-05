#pragma once

#include "th06/anm.h"

#include "core/base/result.h"
#include "stg/chain.h"
#include "stg/msg.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the dialogue scripts (MSG) of a stage and the interface over the
// play area. A dialogue holds the enemy timeline, stops the player from
// shooting and bombing, and ends the stage: its update returns the stage
// clear and the end of the stage to the caller. The interface keeps the state
// of the boss bar, the banners and the popups that other modules show. Their
// sprite scripts run in the update and draw callbacks record graphics. While
// the game is frozen, the update does nothing. Names and texts are UTF-8.

#define GUI_LINE_SCRIPT 0x702 // the script of the first dialogue line

// Holds a message shown for a while at a fixed place.
typedef struct {
    bool shown;
    TIMER timer;
    int32_t value;
    VEC3 pos;
} GUI_POPUP;

typedef struct {
    struct {
        int32_t script; // negative while no dialogue runs
        int32_t pc; // the next instruction of script
        TIMER timer;
        int32_t wait_frames; // since the last line of text showed
        // Holds the releases that the script grants the timeline. The
        // timeline does not wait while it is above 0. Counts down each
        // frame.
        uint32_t timeline_release;
        bool skippable; // the skip button fast-forwards the script
        ANM_VM portraits[MSG_SIDE_COUNT];
        ANM_VM lines[MSG_LINE_COUNT];
        ANM_VM nameplates[MSG_LINE_COUNT];
        // Point at the texts in the loaded dialogue file that the lines and
        // the nameplates show.
        const char *line_texts[MSG_LINE_COUNT];
        const char *nameplate_texts[MSG_LINE_COUNT];
    } msg;

    // Holds the boss of the boss bar, which the enemies and their scripts
    // show.
    struct {
        bool present; // stops the spawns of the timeline
        int32_t seconds; // left on the timer; scales the spell card bonus
        int32_t lives; // the number at the left of the bar
        float health; // the life as a fraction of the maximum
    } boss;

    struct {
        ANM_VM stage_name;
        ANM_VM song_name;
        int32_t song; // the song of g_Stage->data that song_name shows
        ANM_VM bomb_portrait;
        ANM_VM bomb_name;
        const char *bomb_text;
        float bomb_width;
        ANM_VM spell_portrait;
        ANM_VM spell_name;
        const char *spell_text;
        float spell_width;
    } banners;

    // Holds the loading screen between stages. It shows while its sprite
    // is not negative.
    ANM_VM loading;

    struct {
        GUI_POPUP bonus; // the bonus for cleared bullets
        GUI_POPUP full_power;
        GUI_POPUP spell_bonus; // the bonus of a captured spell card
    } popups;
} GUI;

// Holds what the dialogue asks of the scene in the current frame.
typedef struct {
    // The stage is cleared: the stage clear bonus shows.
    bool stage_cleared;
    // The stage is over: the game goes on to the next stage, the score
    // entry, the ending or the title.
    bool stage_ended;
} GUI_RESULT;

extern const GUI *const g_Gui;

// Adds the update element (priority 12), which runs calc; gui/draw.h adds
// the draw element. calc runs Gui_Update and applies its result. Adding loads
// the portraits and the dialogue file of g_Session->run.stage. Outside a next
// stage, it also resets g_Gui and loads the interface, the loading screen and
// the portraits of the character. In a next stage, it keeps them and lets the
// loading screen leave. A dialogue file fails the add when a script runs past
// the file, an instruction has fewer arguments than its opcode reads, a text is
// neither UTF-8 nor CP932, or an instruction names a side, a line or a song out
// of range. The jdiff of the dialogue file from the patches then changes the
// text of its lines, as thcrap's MSG patcher does, and a line past the second
// of a box is dropped. A replaced line with a translator note shows the note.
// As thcrap marks the lines, the note hides at the first replaced line of a
// script and at the first replaced line of another box after the note.
RESULT Gui_Register(CHAIN_STATUS (*calc)(void *arg));

// Runs the interface and the dialogue script for a frame, unless game time
// is frozen. Returns what the script asks of the scene.
GUI_RESULT Gui_Update(void);

// Removes the update element and releases the stage's portraits and dialogue
// file. Outside a next stage, also releases the rest.
void Gui_Remove(void);

// Starts dialogue script index of the dialogue file. Does nothing when
// the file has no such script. Script 0 or 10 on stage 6 or 7 also loads
// the effect sprites of that stage, and on stage 7 a third portrait of
// the boss. A failed load is logged.
void Gui_StartMsg(int32_t index);
bool Gui_IsMsgRunning(void);

// Returns whether a dialogue runs and grants the timeline no release.
bool Gui_MsgHoldsTimeline(void);
bool Gui_IsMsgSkippable(void);

// Returns whether the loading screen is fully up: its sprite shows and
// its script waits at a stop. The stage background is not drawn then.
bool Gui_IsLoadingShown(void);

// Shows the name of the bomb with portrait sprite. Name stays in use
// until the next call.
void Gui_ShowBombName(int32_t sprite, const char *name);

// Makes the name of the bomb leave.
void Gui_EndBombName(void);

// Shows the name of a spell card with portrait sprite 0x4a8 + sprite.
// Name stays in use until the next call. Hides the shown translator note
// first, as thcrap does when a spell card starts.
void Gui_ShowSpellCardName(int32_t sprite, const char *name);

// Makes the name of the spell card leave.
void Gui_EndSpellCardName(void);

// Shows bonus in popups.spell_bonus until its timer reaches 280.
void Gui_ShowSpellCardBonus(int32_t bonus);

// Shows bonus in popups.bonus until its timer reaches 250.
void Gui_ShowBonusPopup(int32_t bonus);

// Shows popups.full_power until its timer reaches 180.
void Gui_ShowFullPowerPopup(void);

// Shows the boss bar for a new boss at full health.
void Gui_ShowBoss(void);

// Lets the boss bar leave.
void Gui_HideBoss(void);

// Shows seconds left on the boss timer.
void Gui_ShowBossSeconds(int32_t seconds);

// Shows the life of the boss, as a fraction of the maximum.
void Gui_ShowBossHealth(float health);

// Shows the number of lives at the left of the boss bar.
void Gui_ShowBossLives(int32_t lives);
