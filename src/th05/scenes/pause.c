#include "th05/scenes/pause.h"

#include "th05/assets/state.h"
#include "th05/display/text.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/wait.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    PAUSE_INITIAL_RELEASE,
    PAUSE_MENU,
    PAUSE_FINAL_RELEASE,
    PAUSE_COMPLETE,
} PAUSE_PHASE;

typedef enum {
    PAUSE_WAIT,
    PAUSE_RESUME,
    PAUSE_QUIT,
} PAUSE_RESULT;

static const uint8_t m_Title[] = { 0xf0, 0xf1 };
static const uint8_t m_Resume[] = { 0xf2, 0xf3 };
static const uint8_t m_Quit[] = { 0xf4, 0xf5 };

static struct {
    const PAUSE_ASSETS *assets;
    WAIT wait;
    INPUT_KEY_WAIT key;
    PAUSE_PHASE phase;
    PAUSE_RESULT result;
    uint8_t selected;
} m_Pause;

static void M_Labels(void)
{
    Text_PutGaijiText(
        26, 14, m_Resume, sizeof(m_Resume),
        m_Pause.selected == 0 ? TEXT_WHITE | TEXT_UNDERLINE : TEXT_YELLOW);
    Text_PutGaijiText(
        26, 15, m_Quit, sizeof(m_Quit),
        m_Pause.selected != 0 ? TEXT_WHITE | TEXT_UNDERLINE : TEXT_YELLOW);
}

static void M_Begin(const PAUSE_ASSETS *const assets)
{
    ASSERT(m_Pause.assets == nullptr);
    memset(&m_Pause, 0, sizeof(m_Pause));
    m_Pause.assets = assets;
}

static PAUSE_RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Pause.assets != nullptr);
    while (true) {
        if (m_Pause.phase == PAUSE_COMPLETE) {
            return m_Pause.result;
        }
        if (!Wait_Ready(&m_Pause.wait)) {
            return PAUSE_WAIT;
        }
        if (m_Pause.phase == PAUSE_INITIAL_RELEASE
            || m_Pause.phase == PAUSE_FINAL_RELEASE) {
            const uint16_t held = m_Pause.phase == PAUSE_FINAL_RELEASE
                ? GAME_KEY_CANCEL
                : UINT16_MAX;
            if ((g_Input->actions & held) != 0) {
                Input_KeepSample(sample);
                if ((g_Input->actions & held) != 0) {
                    Wait_Ticks(&m_Pause.wait, 1);
                    return PAUSE_WAIT;
                }
            }
            if (m_Pause.phase == PAUSE_FINAL_RELEASE) {
                Text_PutText(26, 12, &m_Pause.assets->blank_row, TEXT_WHITE);
                Text_PutText(26, 14, &m_Pause.assets->blank_row, TEXT_WHITE);
                Text_PutText(26, 15, &m_Pause.assets->blank_row, TEXT_WHITE);
                m_Pause.result =
                    m_Pause.selected == 0 ? PAUSE_RESUME : PAUSE_QUIT;
                m_Pause.phase = PAUSE_COMPLETE;
                return m_Pause.result;
            }
            Text_PutGaijiText(26, 12, m_Title, sizeof(m_Title), TEXT_YELLOW);
            M_Labels();
            Input_StartKeyWait(&m_Pause.key, true);
            m_Pause.phase = PAUSE_MENU;
            return PAUSE_WAIT;
        }
        if (!Input_StepKeyWait(&m_Pause.key, sample, true)) {
            return PAUSE_WAIT;
        }
        const uint16_t keys = g_Input->actions;
        if ((keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0) {
            m_Pause.selected = 1 - m_Pause.selected;
            M_Labels();
        }
        if ((keys & GAME_KEY_QUIT) != 0) {
            m_Pause.result = PAUSE_QUIT;
            m_Pause.phase = PAUSE_COMPLETE;
            return PAUSE_QUIT;
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.selected = 0;
            m_Pause.phase = PAUSE_FINAL_RELEASE;
        } else if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            m_Pause.phase = PAUSE_FINAL_RELEASE;
        } else {
            Input_StartKeyWait(&m_Pause.key, false);
        }
    }
}

static void M_End(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

static void M_SceneUpdate(void)
{
    Input_TrackKeyFrame(&m_Pause.key, g_InputSample);
    const PAUSE_RESULT result = M_Update(g_InputSample);
    if (result != PAUSE_WAIT) {
        Scene_Notify(SCENE_EVENT_RESUME_GAME);
        Gameplay_ResumePause(result == PAUSE_QUIT);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->pause);
    Input_BeginKeyFrames(&m_Pause.key, g_InputSample);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
