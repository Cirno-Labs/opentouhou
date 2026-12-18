#include "th09/scenes/pause.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/color.h"

#include <string.h>

#define M_SPRITE_COUNT 7
#define M_CLOSE_FRAMES 20
#define M_CHOOSE_FRAMES 4
#define M_HIGHLIGHT 0xffffffffu
#define M_WARNING COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0xff, 0x50, 0x50, 0x50)

typedef enum {
    M_OPEN,
    M_RESUME,
    M_QUIT,
    M_RESUMING,
    M_QUIT_YES,
    M_QUIT_NO,
    M_RETRY_YES,
    M_RETRY_NO,
    M_QUITTING,
    M_RETRYING,
} M_STATE;

typedef struct {
    M_STATE state;
    int32_t frames;
    ANM_VM sprites[M_SPRITE_COUNT];
} M_MENU;

static M_MENU m_Menu;

static const VEC3 m_Raised = { -4.0f, -4.0f, 0.0f };

static void M_Interrupt(
    M_MENU *const menu, const int32_t first, const int32_t count,
    const int16_t interrupt)
{
    for (int32_t i = first; i < first + count; i++) {
        menu->sprites[i].pending_interrupt = interrupt;
    }
}

static void M_Close(M_MENU *const menu, const M_STATE state)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (menu->sprites[i].shown) {
            menu->sprites[i].pending_interrupt = 2;
        }
    }
    menu->state = state;
    menu->frames = 0;
}

static void M_Open(M_MENU *const menu)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        Anm_StartScript(&menu->sprites[i], i + 1);
    }
    M_Interrupt(menu, 0, 3, 1);
    Anm_SetSprite(&menu->sprites[6], g_Session->run.difficulty + 0x7d);
    menu->state = M_RESUME;
    menu->frames = 0;
}

static void M_Highlight(
    M_MENU *const menu, const int32_t first, const bool second,
    const uint32_t color)
{
    ANM_VM *const a = &menu->sprites[first];
    ANM_VM *const b = &menu->sprites[first + 1];
    a->color = second ? M_DIM : color;
    b->color = second ? color : M_DIM;
    a->pos_offset = second ? (VEC3) {} : m_Raised;
    b->pos_offset = second ? m_Raised : (VEC3) {};
}

static void M_Choose(M_MENU *const menu)
{
    const bool quit = menu->state == M_QUIT;
    M_Highlight(menu, 1, quit, M_HIGHLIGHT);
    if (menu->frames < M_CHOOSE_FRAMES) {
        return;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_up | BUTTONS_MASK_down)) {
        menu->state = quit ? M_RESUME : M_QUIT;
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu, 0, 3, 2);
        if (quit) {
            M_Interrupt(menu, 3, 3, 1);
            menu->state = M_QUIT_NO;
        } else {
            menu->state = M_RESUMING;
        }
        menu->frames = 0;
    }
}

static void M_Confirm(M_MENU *const menu)
{
    const M_STATE state = menu->state;
    const bool retry = state == M_RETRY_YES || state == M_RETRY_NO;
    const bool yes = state == M_QUIT_YES || state == M_RETRY_YES;
    M_Highlight(menu, 4, !yes, M_WARNING);
    if (menu->frames < M_CHOOSE_FRAMES) {
        return;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_up | BUTTONS_MASK_down)) {
        const M_STATE on_yes = retry ? M_RETRY_YES : M_QUIT_YES;
        const M_STATE on_no = retry ? M_RETRY_NO : M_QUIT_NO;
        menu->state = yes ? on_no : on_yes;
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_SHOT);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu, 3, 3, 2);
        if (yes) {
            menu->state = menu->state == M_QUIT_YES ? M_QUITTING : M_RETRYING;
        } else {
            M_Interrupt(menu, 0, 3, 1);
            if (menu->state == M_QUIT_NO) {
                menu->state = M_QUIT;
            }
        }
        menu->frames = 0;
    }
}

static void M_Leave(const SCENE_EVENT event)
{
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(event);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    Session_SetPaused(true);
    Sound_PauseMusic();
    Sound_PlayEffect(SOUND_EFFECT_PAUSE);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_menu)
        && menu->state != M_RESUMING) {
        M_Close(menu, M_RESUMING);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_quit)
        && menu->state != M_QUITTING) {
        M_Close(menu, M_QUITTING);
    }
    switch (menu->state) {
    case M_OPEN:
        M_Open(menu);
        M_Choose(menu);
        break;
    case M_RESUME:
    case M_QUIT:
        M_Choose(menu);
        break;
    case M_QUIT_YES:
    case M_QUIT_NO:
    case M_RETRY_YES:
    case M_RETRY_NO:
        M_Confirm(menu);
        break;
    case M_RESUMING:
        if (menu->frames >= M_CLOSE_FRAMES) {
            Sound_ResumeMusic();
            Scene_Notify(SCENE_EVENT_DONE);
            return CHAIN_CONTINUE;
        }
        break;
    case M_QUITTING:
        if (menu->frames >= M_CLOSE_FRAMES) {
            M_Leave(SCENE_EVENT_DONE);
            return CHAIN_CONTINUE;
        }
        break;
    case M_RETRYING:
        if (menu->frames >= M_CLOSE_FRAMES) {
            const bool restart = g_Session->run.mode == SESSION_MODE_MATCH
                || g_Session->run.difficulty == DIFFICULTY_EXTRA;
            if (restart) {
                Sound_StopMusic();
            }
            M_Leave(restart ? SCENE_EVENT_RESTART : SCENE_EVENT_RETRY);
            return CHAIN_CONTINUE;
        }
        break;
    }
    Anm_StepVms(menu->sprites, M_SPRITE_COUNT);
    menu->frames++;
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view =
        Anm_GetScreenView(g_Playfield->viewports[SIDE_SHARED], ANM_VIEW_SCREEN);
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (m_Menu.sprites[i].shown) {
            Anm_DrawUnrotated(&m_Menu.sprites[i], &draw);
        }
    }
}

static void M_End(const SCENE to)
{
    Session_SetPaused(false);
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = 1,
    .draw_priority = 0x22,
};
