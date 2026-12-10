#include "th05/scenes/verdict.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/verdict.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    VERDICT_START,
    VERDICT_FADE_IN,
    VERDICT_COMMENTARY,
    // input_wait_for_change(0).
    VERDICT_KEY,
    VERDICT_FADE_OUT,
    VERDICT_COMPLETE,
} VERDICT_PHASE;

static const VERDICT_LAYOUT m_Layout = {
    .left = 336,
    .top = 48,
    .color = 2,
    .comment_color = 6,
};

static struct {
    const VERDICT_ASSETS *assets;
    WAIT wait;
    FADE fade;
    VERDICT_PHASE phase;
    INPUT_KEY_WAIT key;
} m_Verdict;

// Drains ready work through the next original wait; returns completion.
static bool M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_Verdict.wait)) {
            return false;
        }
        m_Verdict.wait.kind = WAIT_READY;
        switch (m_Verdict.phase) {
        case VERDICT_START:
            Palette_SetTone(0);
            Video_AccessPage(1);
            Palette_Import(m_Verdict.assets->data->picture.palette);
            Palette_Show();
            Draw_Picture(&m_Verdict.assets->data->picture, 0, 0);
            Video_CopyPage(0);
            Fade_Begin(&m_Verdict.fade, PALETTE_FADE_FROM_BLACK, 4);
            m_Verdict.phase = VERDICT_FADE_IN;
            break;
        case VERDICT_FADE_IN:
            if (!Fade_Update(&m_Verdict.fade)) {
                return false;
            }
            Video_AccessPage(0);
            Video_ShowPage(0);
            Verdict_Draw(&m_Layout);
            Wait_Delay(&m_Verdict.wait, 64);
            m_Verdict.phase = VERDICT_COMMENTARY;
            return false;
        case VERDICT_COMMENTARY:
            Verdict_DrawComments();
            Input_StartKeyWait(&m_Verdict.key, false);
            m_Verdict.phase = VERDICT_KEY;
            break;
        case VERDICT_KEY:
            if (!Input_StepKeyWait(&m_Verdict.key, sample, false)) {
                return false;
            }
            Fade_Begin(&m_Verdict.fade, PALETTE_FADE_TO_BLACK, 2);
            m_Verdict.phase = VERDICT_FADE_OUT;
            break;
        case VERDICT_FADE_OUT:
            if (!Fade_Update(&m_Verdict.fade)) {
                return false;
            }
            m_Verdict.phase = VERDICT_COMPLETE;
            break;
        case VERDICT_COMPLETE:
            return true;
        }
    }
}

static void M_SceneUpdate(void)
{
    Input_TrackKeyFrame(&m_Verdict.key, g_InputSample);
    if (m_Verdict.phase == VERDICT_COMPLETE || !M_Update(g_InputSample)) {
        return;
    }
    if (g_Session->end_sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    ASSERT(g_Assets->verdict.data != nullptr);
    memset(&m_Verdict, 0, sizeof(m_Verdict));
    m_Verdict.assets = &g_Assets->verdict;
    Input_BeginKeyFrames(&m_Verdict.key, g_InputSample);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_Verdict, 0, sizeof(m_Verdict));
}

const SCENE_STRATEGY g_SceneVerdict = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
