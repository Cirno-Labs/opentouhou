#include "th095/scenes/help.h"

#include "th095/buttons.h"
#include "th095/menu.h"
#include "th095/sound.h"

#include "core/base/log.h"
#include "core/host.h"
#include "core/vfs.h"

#include <stdio.h>

#define M_CALC_PRIORITY 4

#define M_HEADING_SCRIPT 0x18
#define M_PAGE_SCRIPT 0x90
#define M_FIRST_TOPIC_SCRIPT 0x91

#define M_INPUT_CALCS 20
#define M_BACKGROUND_FADE 1

typedef enum {
    M_DISMISS = 1,
    M_SELECT_TOPIC = 2, // and M_SELECT_TOPIC + 1 deselects
} M_INTERRUPT;

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_TOPICS = 1,
    M_PHASE_LOADED = 3, // the page was asked for, and loads in the next calc
    M_PHASE_PAGE = 4,
} M_PHASE;

static void M_ShowTopics(void)
{
    for (int32_t i = 0; i < HELP_PAGE_COUNT; i++) {
        const bool selected = i == g_Menu->cursor.selection;
        Menu_Interrupt(
            M_FIRST_TOPIC_SCRIPT + i, (int16_t)(M_SELECT_TOPIC + !selected));
    }
}

static void M_SpawnTopics(void)
{
    for (int32_t i = 0; i < HELP_PAGE_COUNT; i++) {
        Menu_Spawn(M_FIRST_TOPIC_SCRIPT + i);
        const bool selected = i == g_Menu->cursor.selection;
        Menu_Interrupt(
            M_FIRST_TOPIC_SCRIPT + i, (int16_t)(M_SELECT_TOPIC + !selected));
    }
}

static void M_DismissTopics(void)
{
    for (int32_t i = 0; i < HELP_PAGE_COUNT; i++) {
        Menu_Interrupt(M_FIRST_TOPIC_SCRIPT + i, M_DISMISS);
    }
}

// Puts the selected page's image into the help's texture. A page that does
// not load leaves the texture as it was.
static void M_LoadPage(void)
{
    char path[16];
    snprintf(path, sizeof(path), HELP_PAGE_PATH, g_Menu->cursor.selection);
    READER reader;
    if (!Result_Log(
            Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return;
    }
    Result_Log(
        Anm_PasteImage(MENU_CONTENT_TEXTURE, &reader, 0), LOG_LEVEL_WARNING);
    Reader_Close(&reader);
}

static void M_AskPage(void)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    Menu_SetPhase(M_PHASE_LOADED);
    M_DismissTopics();
}

static void M_Enter(void)
{
    Menu_Push();
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_LEFT, M_BACKGROUND_FADE);
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_RIGHT, M_BACKGROUND_FADE);
    Menu_EnterSubmenu(M_HEADING_SCRIPT);
    Menu_SetPhase(M_PHASE_TOPICS);
    Menu_SetCount(HELP_PAGE_COUNT);
    Menu_Select(0);
    Anm_ClearTexture(MENU_CONTENT_TEXTURE);
    M_SpawnTopics();
}

static void M_Leave(void)
{
    Menu_Pop();
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    Menu_LeaveSubmenu(M_HEADING_SCRIPT);
    M_DismissTopics();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Scene_Notify(SCENE_EVENT_DONE);
}

static void M_UpdateTopics(void)
{
    if (g_Menu->timer.current < M_INPUT_CALCS) {
        return;
    }
    if (Menu_MoveCursor()) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
        M_ShowTopics();
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_AskPage();
    } else if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

// Turns to the next page or the one before, if there is one, and returns
// whether it did.
static bool M_TurnPage(void)
{
    int32_t delta = 0;
    const int32_t page = g_Menu->cursor.selection;
    if (Buttons_IsPressed(BUTTONS_MASK_right) && page < HELP_PAGE_COUNT - 1) {
        delta = 1;
    } else if (Buttons_IsPressed(BUTTONS_MASK_left) && page > 0) {
        delta = -1;
    } else {
        return false;
    }
    Sound_PlayEffect(SOUND_EFFECT_SHUTTER);
    Menu_MoveCursorBy(delta);
    Menu_Interrupt(M_PAGE_SCRIPT, M_DISMISS);
    M_AskPage();
    return true;
}

static void M_UpdatePage(void)
{
    if (g_Menu->timer.current < M_INPUT_CALCS || M_TurnPage()) {
        return;
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok | BUTTONS_MASK_cancel)) {
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
        Menu_SetPhase(M_PHASE_TOPICS);
        Menu_Interrupt(M_PAGE_SCRIPT, M_DISMISS);
        M_SpawnTopics();
    }
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        M_Enter();
        break;
    case M_PHASE_TOPICS:
        M_UpdateTopics();
        break;
    case M_PHASE_LOADED:
        M_LoadPage();
        Menu_Spawn(M_PAGE_SCRIPT);
        Menu_ContinuePhase(M_PHASE_PAGE);
        [[fallthrough]];
    case M_PHASE_PAGE:
        M_UpdatePage();
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneHelp = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};
