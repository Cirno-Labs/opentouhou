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
    // input_wait_for_change(0): the spin while a key is held, then the
    // sense after each VSync edge.
    VERDICT_RELEASE,
    VERDICT_PRESS,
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
    // The key wait's VSync edge, and the current host frame's.
    VSYNC_WAIT edge;
    VSYNC_WAIT frame_edge;
    INPUT_SAMPLE frame_sample;
    INPUT_SAMPLE previous_sample;
} m_Verdict;

// Notes each new host frame's sample and keeps the one before it.
static void M_TrackFrame(const INPUT_SAMPLE *const sample)
{
    if (sample->frame_microseconds
        == m_Verdict.frame_sample.frame_microseconds) {
        return;
    }
    m_Verdict.previous_sample = m_Verdict.frame_sample;
    m_Verdict.frame_sample = *sample;
    Wait_BeginEdge(&m_Verdict.frame_edge);
}

// Steps input_wait_for_change(0), as the Game Over key wait does: spins
// while a key is held, then senses after each VSync edge until one is
// pressed. Neither restarts count1. The spin sees a frame's keys only once
// that frame's VSync came, and the previous frame's keys before. Reports
// whether a key was pressed.
static bool M_InputWait(const INPUT_SAMPLE *const sample)
{
    if (m_Verdict.phase == VERDICT_RELEASE) {
        const bool synced = Wait_EdgeReady(&m_Verdict.frame_edge);
        Input_KeepSample(synced ? sample : &m_Verdict.previous_sample);
        if (g_Input->actions != 0) {
            return false;
        }
        m_Verdict.phase = VERDICT_PRESS;
    } else {
        Input_KeepSample(sample);
        if (g_Input->actions != 0) {
            return true;
        }
    }
    Wait_BeginEdge(&m_Verdict.edge);
    return false;
}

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
            m_Verdict.phase = VERDICT_RELEASE;
            break;
        case VERDICT_RELEASE:
        case VERDICT_PRESS:
            if (m_Verdict.phase == VERDICT_PRESS
                && !Wait_EdgeReady(&m_Verdict.edge)) {
                return false;
            }
            if (!M_InputWait(sample)) {
                if (m_Verdict.phase == VERDICT_RELEASE) {
                    return false;
                }
                break;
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
    M_TrackFrame(g_InputSample);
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
    m_Verdict.frame_sample = *g_InputSample;
    m_Verdict.previous_sample = *g_InputSample;
    Wait_BeginEdge(&m_Verdict.frame_edge);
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
