#pragma once

// The state of the th08 module fakes (fakes/<module>.c). Each fake
// implements its module's whole header, records its calls here and reads
// its answers from here; a test clears the structs of the fakes it links
// before use.

#include "th08/gui.h"
#include "th08/player.h"
#include "th08/stage.h"

#include "core/base/result.h"

#include <stdint.h>

typedef struct {
    bool msg_running;
    bool msg_holds_timeline;
    bool msg_skippable;
    bool loading_shown;
    int32_t msg_started;
    int32_t loading_bar_starts;
    int32_t spell_bonus_count;
    int32_t spell_bonus;
    int32_t bonus_popup_count;
    int32_t bonus_popup;
    int32_t full_power_popup_count;
    int32_t spell_failed_popup_count;
    bool spell_failed_last;
    int32_t clock_starts;
    int32_t clock_advances;
    int32_t clock_ends;
    int32_t clock_hides;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
    GUI_RESULT result; // what Gui_Update returns
    CHAIN_STATUS (*calc)(void *arg); // what Gui_Register was given
} FAKE_GUI;

typedef struct {
    STAGE state; // what g_Stage shows
    uint32_t tint;
    RESULT (*on_register)(void);
    void (*on_remove)(void);
} FAKE_STAGE;

extern FAKE_GUI fake_Gui;
// What g_Gui shows.
extern GUI fake_GuiState;
// What g_Player shows, and what Player_IsYoukai answers.
extern PLAYER fake_PlayerState;
extern FAKE_STAGE fake_Stage;
