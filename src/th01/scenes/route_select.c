#include "th01/scenes/route_select.h"

#include "th01/assets/loaders/route_select.h"
#include "th01/assets/state.h"
#include "th01/audio.h"
#include "th01/display/colors.h"
#include "th01/display/draw.h"
#include "th01/display/video.h"
#include "th01/gameplay.h"
#include "th01/input.h"
#include "th01/player.h"
#include "th01/session.h"
#include "th01/stage.h"
#include "th01/strings.h"
#include "th01/wait.h"

#include "core/base/utils.h"

#include <string.h>

typedef enum {
    ROUTE_SELECT_DONE,
    ROUTE_SELECT_INITIAL_WAIT,
    ROUTE_SELECT_CHOOSE,
    ROUTE_SELECT_REPEAT_WAIT,
} ROUTE_SELECT_PHASE;

typedef struct {
    STRING text;
    int16_t left;
    int16_t top;
    uint8_t color;
} ROUTE_LINE;

typedef struct {
    ROUTE_SELECT_PHASE phase;
    uint8_t selection;
    bool holding_up;
    bool holding_down;
} ROUTE_SELECT;

static ROUTE_SELECT m_Selection;

// The width in pixels that Video_CopyDoubled rounds down to.
#define M_COPY_CELL 16

static const ROUTE_LINE m_Lines[] = {
    { STRING_ROUTE_SELECT_CLEAR, 64, 64, 7 },
    { STRING_ROUTE_SELECT_CONGRATULATIONS, 32, 96, 7 },
    { STRING_ROUTE_SELECT_PROMPT, 32, 180, 7 },
    { STRING_ROUTE_SELECT_MAKAI, 256, 250, 1 },
    { STRING_ROUTE_SELECT_JIGOKU, 256, 300, 3 },
};

static void M_Palette(const uint8_t route)
{
    Colors_SetColor(route == SESSION_ROUTE_MAKAI ? 1 : 3, 15, 15, 15);
    Colors_SetColor(route == SESSION_ROUTE_MAKAI ? 3 : 1, 9, 9, 9);
}

static void M_Draw(const ROUTE_SELECT_ASSETS *const assets)
{
    COLORS saved = g_Colors->saved;
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &saved.colors[color][component];
            if (*value > 0) {
                *value -= 4;
            }
        }
    }
    for (int32_t component = 0; component < 3; component++) {
        saved.colors[7][component] = 15;
    }
    Colors_Set(&saved);
    Video_AccessPage(1);
    Video_Clear();
    const DRAW_TEXT_STYLE style = { .clear_background = true };
    for (int32_t line = 0; line < 5; line++) {
        const char *const text = g_Strings[m_Lines[line].text];
        Draw_Text(
            assets->font, text, 0, line * 32, m_Lines[line].color, &style);
    }
    Video_AccessPage(0);
    M_Palette(0);
    for (int32_t line = 0; line < 5; line++) {
        const char *const text = g_Strings[m_Lines[line].text];
        // The copy rounds its width down to whole cells, so this rounds up.
        const int32_t measured = Draw_MeasureText(assets->font, text, &style);
        const int32_t cells = (measured + M_COPY_CELL - 1) / M_COPY_CELL;
        // The clamp keeps a long translation on the screen.
        const int32_t room = (VIDEO_WIDTH - m_Lines[line].left) / 2;
        const int16_t width = (int16_t)MIN(cells * M_COPY_CELL, room);
        Video_CopyDoubled(
            m_Lines[line].left, m_Lines[line].top, 0, (int16_t)(line * 32),
            width, 16);
    }
    Video_CopyRect(0, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 1, 0, 0);
    Sprite_PtnPut(assets->stage, ORB_FIRST_IMAGE, -1, 128, 250);
}

// Polls input only at completed fifty-count or five-count waits; a held
// confirm and the paused-Return shot still count.
static bool M_Resume(
    const ROUTE_SELECT_ASSETS *const assets, const INPUT_SAMPLE *const raw)
{
    while (true) {
        switch (m_Selection.phase) {
        case ROUTE_SELECT_DONE:
            return true;
        case ROUTE_SELECT_INITIAL_WAIT:
            if (!Wait_DelayReady(50)) {
                return false;
            }
            m_Selection.phase = ROUTE_SELECT_CHOOSE;
            break;
        case ROUTE_SELECT_CHOOSE: {
            if (Input_SenseGame(raw, false)) {
                Player_Hit();
            }
            if ((g_Input->up && !m_Selection.holding_up)
                || (g_Input->down && !m_Selection.holding_down)) {
                Sprite_Restore16(
                    128, m_Selection.selection == 0 ? 250 : 300, 32, 32);
                m_Selection.selection ^= 1;
                Sprite_PtnPut(
                    assets->stage, ORB_FIRST_IMAGE, -1, 128,
                    m_Selection.selection == 0 ? 250 : 300);
                M_Palette(m_Selection.selection);
            }
            m_Selection.holding_up = g_Input->up;
            m_Selection.holding_down = g_Input->down;
            if (g_Input->shot || g_Input->ok) {
                Audio_PlayEffect(AUDIO_EFFECT_CONFIRM);
                StageObjects_ActivateGroup(
                    m_Selection.selection == 0 //
                        ? assets->makai
                        : assets->jigoku);
                Session_ChooseRoute(m_Selection.selection);
                Stage_Clear();
                Player_Hit();
                m_Selection.phase = ROUTE_SELECT_DONE;
                return true;
            }
            m_Selection.phase = ROUTE_SELECT_REPEAT_WAIT;
            break;
        }
        case ROUTE_SELECT_REPEAT_WAIT:
            if (!Wait_DelayReady(5)) {
                return false;
            }
            m_Selection.phase = ROUTE_SELECT_CHOOSE;
            break;
        }
    }
}

// Reuses count1 at once for the initial fifty-count wait.
static bool M_Start(
    const ROUTE_SELECT_ASSETS *const assets, const INPUT_SAMPLE *const raw)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
    m_Selection.phase = ROUTE_SELECT_INITIAL_WAIT;
    M_Draw(assets);
    Input_ClearGame();
    return M_Resume(assets, raw);
}

static ROUTE_SELECT_ASSETS M_Assets(void)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    return (ROUTE_SELECT_ASSETS) {
        .font = &a->route_font,
        .stage = &a->boss_stage,
        .makai = &a->groups[1],
        .jigoku = &a->groups[2],
    };
}

static RESULT M_Init(void)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    const ROUTE_SELECT_ASSETS assets = M_Assets();
    if (M_Start(&assets, g_InputSample)) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    return OK;
}

static void M_Update(void)
{
    const ROUTE_SELECT_ASSETS assets = M_Assets();
    if (M_Resume(&assets, g_InputSample)) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

const SCENE_STRATEGY g_SceneRouteSelect = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
