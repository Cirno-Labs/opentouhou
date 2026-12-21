#include "th09/scenes/game_over.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/gui.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/color.h"

#include <string.h>

#define M_HIGHLIGHT COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_DIM COLOR_ARGB(0xff, 0x50, 0x50, 0x50)
// The story's menu shows ascii.anm's scripts 8 to 12: a title, yes, no,
// a frame and the continues left, sprite 0x78 less those used. Extra's
// shows scripts 0x11 to 0x13.
#define M_YES_SPRITE 1
#define M_CREDITS_SPRITE 4
#define M_SPRITE_COUNT 5
#define M_STORY_SCRIPT 8
#define M_EXTRA_SCRIPT 0x11
#define M_EXTRA_SPRITE_COUNT 3
#define M_CREDITS_FRAME 0x78
#define M_MAX_CONTINUES 3
#define M_CLOSE_FRAMES 20
#define M_CALC_PRIORITY 1
#define M_DRAW_PRIORITY 0x22
// The original plays effect 0 as the cursor moves.
#define M_MOVE_SOUND SOUND_EFFECT_PLAYER_SHOT

typedef enum {
    M_OPEN = 0,
    M_ON_NO = 1, // where the menu opens
    M_ON_YES = 2,
    M_CONTINUING = 3,
    M_GIVING_UP = 4,
} M_STATE;

typedef struct {
    int32_t state;
    int32_t state_frames;
    ANM_VM sprites[M_SPRITE_COUNT];
} M_MENU;

static M_MENU m_Menu;

static const VEC3 m_Raised = { -4.0f, -4.0f, 0.0f };

static void M_Interrupt(ANM_VM *const sprites)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        sprites[i].pending_interrupt = 1;
    }
}

static void M_Hide(ANM_VM *const sprites)
{
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        sprites[i].shown = false;
    }
}

// Leaves the match for event from the gameplay below.
static void M_Leave(const SCENE_EVENT event)
{
    Scene_Notify(SCENE_EVENT_DONE);
    Scene_Notify(event);
}

static void M_Open(M_MENU *const menu)
{
    if (g_Session->run.mode != SESSION_MODE_EXTRA) {
        for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
            Anm_StartScript(&menu->sprites[i], M_STORY_SCRIPT + i);
        }
        M_Interrupt(menu->sprites);
        const int32_t used = g_Session->sides[SIDE_P1].continues_used;
        Anm_SetSprite(&menu->sprites[M_CREDITS_SPRITE], M_CREDITS_FRAME - used);
    } else {
        for (int32_t i = 0; i < M_EXTRA_SPRITE_COUNT; i++) {
            Anm_StartScript(&menu->sprites[i], M_EXTRA_SCRIPT + i);
            menu->sprites[i].pending_interrupt = 1;
        }
    }
    menu->state = M_ON_NO;
    menu->state_frames = 0;
}

// Highlights yes or no, dims the other, and moves the cursor or chooses.
static void M_Choose(M_MENU *const menu, const bool on_yes)
{
    ANM_VM *const yes = &menu->sprites[M_YES_SPRITE];
    ANM_VM *const no = &menu->sprites[M_YES_SPRITE + 1];
    yes->color = on_yes ? M_HIGHLIGHT : M_DIM;
    no->color = on_yes ? M_DIM : M_HIGHLIGHT;
    yes->pos_offset = on_yes ? m_Raised : (VEC3) {};
    no->pos_offset = on_yes ? (VEC3) {} : m_Raised;
    if (menu->state_frames < 4) {
        return;
    }
    const uint16_t move = BUTTONS_MASK_up | BUTTONS_MASK_down;
    if (Buttons_IsPressed(SIDE_SHARED, move)) {
        menu->state = on_yes ? M_ON_NO : M_ON_YES;
        Sound_PlayEffect(M_MOVE_SOUND);
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Interrupt(menu->sprites);
        menu->state = on_yes ? M_CONTINUING : M_GIVING_UP;
        menu->state_frames = 0;
    }
}

// Continues the story's round, or restarts Extra from its first stage.
static void M_Continue(M_MENU *const menu)
{
    menu->state = M_OPEN;
    menu->state_frames = 0;
    if (g_Session->run.mode == SESSION_MODE_EXTRA) {
        Session_SetRound(0);
        M_Leave(SCENE_EVENT_RESTART);
        return;
    }
    M_Hide(menu->sprites);
    Session_Continue(g_Settings->lives);
    Sound_StopMusic();
    // sound: play the loaded song again from its start.
    Gui_ResetRound();
    Scene_Notify(SCENE_EVENT_DONE);
}

static RESULT M_Init(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    m_Menu.state = M_OPEN;
    m_Menu.state_frames = 0;
    return OK;
}

// Ends the calc on the menu's last frame, as the match stays held then;
// gameplay sees the menu closed and holds that frame too.
static CHAIN_STATUS M_Update(void)
{
    M_MENU *const menu = &m_Menu;
    // title: the original opens the title's state 14 after a game, and
    // the title itself after a replay.
    if (g_Session->run.in_replay
        || g_Session->sides[SIDE_P1].continues_used >= M_MAX_CONTINUES) {
        M_Leave(
            g_Session->run.in_replay //
                ? SCENE_EVENT_DONE
                : SCENE_EVENT_SCORE_ENTRY);
        return CHAIN_CONTINUE;
    }
    switch (menu->state) {
    case M_OPEN:
        M_Open(menu);
        M_Choose(menu, false);
        break;
    case M_ON_YES:
    case M_ON_NO:
        M_Choose(menu, menu->state == M_ON_YES);
        break;
    case M_GIVING_UP:
        if (menu->state_frames >= M_CLOSE_FRAMES) {
            M_Hide(menu->sprites);
            M_Leave(
                g_Session->run.in_replay //
                    ? SCENE_EVENT_DONE
                    : SCENE_EVENT_SCORE_ENTRY);
            return CHAIN_CONTINUE;
        }
        break;
    case M_CONTINUING:
        if (menu->state_frames >= M_CLOSE_FRAMES) {
            M_Continue(menu);
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    Anm_StepVms(menu->sprites, M_SPRITE_COUNT);
    menu->state_frames++;
    return CHAIN_CONTINUE;
}

static void M_Draw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    const VIEWPORT viewport = g_Playfield->viewports[SIDE_SHARED];
    draw.view = Anm_GetScreenView(viewport, ANM_VIEW_SCREEN);
    for (int32_t i = 0; i < M_SPRITE_COUNT; i++) {
        if (m_Menu.sprites[i].shown) {
            Anm_DrawUnrotated(&m_Menu.sprites[i], &draw);
        }
    }
}

static void M_End(const SCENE to)
{
}

const SCENE_STRATEGY g_SceneGameOver = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};
