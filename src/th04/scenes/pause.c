#include "th04/scenes/pause.h"

#include "th04/assets/state.h"
#include "th04/display/text.h"
#include "th04/gameplay.h"
#include "th04/scene_run.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    PAUSE_INITIAL_RELEASE,
    PAUSE_MENU_RELEASE,
    PAUSE_MENU_PRESS,
    PAUSE_FINAL_RELEASE,
    PAUSE_COMPLETE,
} PAUSE_PHASE;

static const uint8_t m_Title[] = { 0xf0, 0xf1 };
static const uint8_t m_Resume[] = { 0xf2, 0xf3 };
static const uint8_t m_Quit[] = { 0xf4, 0xf5 };

static struct {
    const PAUSE_ASSETS *assets;
    WAIT_CLOCK *clock;
    INPUT_FRAME *input;
    WAIT wait;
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

static void M_Poll(const INPUT_SAMPLE *const sample, const PAUSE_PHASE phase)
{
    Input_Reset(m_Pause.input, sample);
    Wait_Delay(&m_Pause.wait, m_Pause.clock, 1);
    m_Pause.phase = phase;
}

void Pause_Begin(
    const PAUSE_ASSETS *const assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    ASSERT(m_Pause.input == nullptr);
    memset(&m_Pause, 0, sizeof(m_Pause));
    m_Pause.assets = assets;
    m_Pause.clock = clock;
    m_Pause.input = input;
}

PAUSE_RESULT Pause_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Pause.input != nullptr);
    while (true) {
        if (m_Pause.phase == PAUSE_COMPLETE) {
            return m_Pause.result;
        }
        if (!Wait_IsReady(&m_Pause.wait, m_Pause.clock)) {
            return PAUSE_WAIT;
        }
        if (m_Pause.phase == PAUSE_INITIAL_RELEASE
            || m_Pause.phase == PAUSE_FINAL_RELEASE) {
            if (m_Pause.input->actions != 0) {
                Input_Reset(m_Pause.input, sample);
                if (m_Pause.input->actions != 0) {
                    Wait_Poll(&m_Pause.wait, m_Pause.clock);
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
            M_Poll(sample, PAUSE_MENU_RELEASE);
            return PAUSE_WAIT;
        }
        Input_Accumulate(m_Pause.input, sample);
        if (m_Pause.phase == PAUSE_MENU_RELEASE) {
            M_Poll(
                sample,
                m_Pause.input->actions == 0 //
                    ? PAUSE_MENU_PRESS
                    : PAUSE_MENU_RELEASE);
            return PAUSE_WAIT;
        }
        const uint16_t keys = m_Pause.input->actions;
        if (keys == 0) {
            M_Poll(sample, PAUSE_MENU_PRESS);
            return PAUSE_WAIT;
        }
        if ((keys & (GAME_KEY_UP | GAME_KEY_DOWN)) != 0) {
            m_Pause.selected = 1 - m_Pause.selected;
            M_Labels();
        }
        if ((keys & GAME_KEY_Q) != 0) {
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
            M_Poll(sample, PAUSE_MENU_RELEASE);
            return PAUSE_WAIT;
        }
    }
}

void Pause_End(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

static void M_SceneUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    const PAUSE_RESULT result = Pause_Update(g_SceneRun.sample);
    if (result != PAUSE_WAIT) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumePause(result == PAUSE_QUIT);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    Pause_Begin(&g_Assets->pause, &g_SceneRun.clock, &g_SceneRun.input);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    Pause_End();
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
