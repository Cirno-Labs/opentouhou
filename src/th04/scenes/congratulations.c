#include "th04/scenes/congratulations.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    CONGRATULATIONS_START,
    CONGRATULATIONS_FADE_IN,
    CONGRATULATIONS_RELEASE_POLL,
    CONGRATULATIONS_RELEASE_SENSE,
    CONGRATULATIONS_PRESS_POLL,
    CONGRATULATIONS_PRESS_SENSE,
    CONGRATULATIONS_FADE_OUT,
    CONGRATULATIONS_COMPLETE,
    CONGRATULATIONS_NAME_ENTRY_DELAY,
} CONGRATULATIONS_PHASE;

static struct {
    const CONGRATULATIONS_ASSETS *assets;
    const PI_IMAGE *picture;
    WAIT wait;
    FADE fade;
    CONGRATULATIONS_PHASE phase;
} m_Congratulations;

static void M_Begin(const CONGRATULATIONS_ASSETS *const assets)
{
    const SESSION *const session = g_Session;
    ASSERT(m_Congratulations.assets == nullptr && assets->data != nullptr);
    const uint8_t rank = session->end_sequence == END_SEQUENCE_EXTRA
        ? 4
        : (uint8_t)session->options.difficulty;
    memset(&m_Congratulations, 0, sizeof(m_Congratulations));
    m_Congratulations.assets = assets;
    m_Congratulations.picture =
        &assets->data->pictures[session->character][rank];
}

static bool M_Update(const INPUT_SAMPLE *const sample)
{
    ASSERT(m_Congratulations.assets != nullptr);
    while (true) {
        if (!Wait_Ready(&m_Congratulations.wait)) {
            return false;
        }
        m_Congratulations.wait.kind = WAIT_READY;
        switch (m_Congratulations.phase) {
        case CONGRATULATIONS_START:
            Video_AccessPage(1);
            Palette_Import(m_Congratulations.picture->palette);
            Palette_Show();
            Draw_Picture(m_Congratulations.picture, 0, 0, UINT16_MAX);
            Video_CopyPage(0);
            Fade_Begin(&m_Congratulations.fade, PALETTE_FADE_FROM_BLACK, 1);
            m_Congratulations.phase = CONGRATULATIONS_FADE_IN;
            break;
        case CONGRATULATIONS_FADE_IN:
            if (!Fade_Update(&m_Congratulations.fade)) {
                return false;
            }
            m_Congratulations.phase = CONGRATULATIONS_RELEASE_POLL;
            break;
        case CONGRATULATIONS_RELEASE_POLL:
        case CONGRATULATIONS_PRESS_POLL:
            Input_KeepSample(sample);
            m_Congratulations.phase =
                m_Congratulations.phase == CONGRATULATIONS_RELEASE_POLL
                ? CONGRATULATIONS_RELEASE_SENSE
                : CONGRATULATIONS_PRESS_SENSE;
            Wait_Delay(&m_Congratulations.wait, 1);
            return false;
        case CONGRATULATIONS_RELEASE_SENSE:
            Input_Accumulate(sample);
            m_Congratulations.phase = g_Input->actions == 0
                ? CONGRATULATIONS_PRESS_POLL
                : CONGRATULATIONS_RELEASE_POLL;
            break;
        case CONGRATULATIONS_PRESS_SENSE:
            Input_Accumulate(sample);
            if (g_Input->actions == 0) {
                m_Congratulations.phase = CONGRATULATIONS_PRESS_POLL;
            } else {
                Fade_Begin(&m_Congratulations.fade, PALETTE_FADE_TO_BLACK, 4);
                m_Congratulations.phase = CONGRATULATIONS_FADE_OUT;
            }
            break;
        case CONGRATULATIONS_FADE_OUT:
            if (!Fade_Update(&m_Congratulations.fade)) {
                return false;
            }
            m_Congratulations.phase = CONGRATULATIONS_COMPLETE;
            break;
        case CONGRATULATIONS_COMPLETE:
        case CONGRATULATIONS_NAME_ENTRY_DELAY:
            return true;
        }
    }
}

static void M_End(void)
{
    memset(&m_Congratulations, 0, sizeof(m_Congratulations));
}

static void M_SceneUpdate(void)
{
    if (m_Congratulations.phase == CONGRATULATIONS_NAME_ENTRY_DELAY) {
        if (Wait_Ready(&m_Congratulations.wait)) {
            Scene_Notify(SCENE_EVENT_ENTER_SCORE);
        }
        return;
    }
    if (!M_Update(g_InputSample)) {
        return;
    }
    if (g_Session->end_sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Audio_FadeSong(4);
        Wait_Delay(&m_Congratulations.wait, 100);
        m_Congratulations.phase = CONGRATULATIONS_NAME_ENTRY_DELAY;
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_Begin(&g_Assets->congratulations);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_End();
}

const SCENE_STRATEGY g_SceneCongratulations = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
