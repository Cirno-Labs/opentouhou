#include "th03/scenes/pause.h"

#include "th03/audio.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/session.h"
#include "th03/wait.h"

#include "pc98/zun/palette.h"

#include <string.h>

typedef enum {
    PAUSE_IDLE,
    PAUSE_RELEASE,
    PAUSE_COMMAND,
    PAUSE_RESUME_RELEASE,
    PAUSE_RESUME_FINISH,
    PAUSE_FADE,
} PAUSE_PHASE;

typedef enum {
    M_WAIT,
    M_RESUME,
    M_QUIT,
} M_RESULT;

typedef struct {
    M_RESULT result;
    bool sensed;
} M_EVENTS;

typedef struct {
    PAUSE_PHASE phase;
    PALETTE_FADE fade;
    uint64_t edge;
    bool both_cpu;
    // The input the battle resumes with.
    INPUT_FRAME input;
} PAUSE;

static PAUSE m_Pause;

static void M_Beep(void)
{
    Audio_ResetEffects();
    Audio_PlayEffect(AUDIO_EFFECT_PAUSE);
    Audio_UpdateEffects();
}

void Pause_Init(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

static M_RESULT M_Step(const uint16_t keys)
{
    switch (m_Pause.phase) {
    case PAUSE_IDLE:
        return M_RESUME;
    case PAUSE_RELEASE:
        if (keys == 0) {
            m_Pause.phase = PAUSE_COMMAND;
        }
        break;
    case PAUSE_COMMAND:
        if ((keys & GAME_KEY_QUIT) != 0) {
            m_Pause.phase = PAUSE_IDLE;
            return M_QUIT;
        }
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Pause.phase = PAUSE_RESUME_RELEASE;
        }
        break;
    case PAUSE_RESUME_RELEASE:
        if (keys == 0) {
            m_Pause.phase = PAUSE_RESUME_FINISH;
        }
        break;
    case PAUSE_RESUME_FINISH:
        M_Beep();
        m_Pause.phase = PAUSE_IDLE;
        return M_RESUME;
    case PAUSE_FADE:
        if (Palette_FadeVSync(&m_Pause.fade)) {
            m_Pause.phase = PAUSE_IDLE;
            return M_QUIT;
        }
        break;
    }
    return M_WAIT;
}

static M_EVENTS M_Start(const bool both_cpu, const INPUT_FRAME *const input)
{
    m_Pause.both_cpu = both_cpu;
    M_EVENTS events = { .result = M_WAIT };
    if (both_cpu) {
        m_Pause.phase = PAUSE_FADE;
        Palette_BeginFade(&m_Pause.fade, PALETTE_BLACK_OUT, 1);
    } else {
        M_Beep();
        m_Pause.phase = PAUSE_RELEASE;
        events.sensed = true;
        M_Step(input->single);
        Wait_ResetFrame();
    }
    m_Pause.edge = g_WaitVSync->edges;
    return events;
}

static M_EVENTS M_Poll(const INPUT_FRAME *const input)
{
    M_EVENTS events = { .result = M_WAIT };
    if (m_Pause.edge == g_WaitVSync->edges) {
        return events;
    }
    m_Pause.edge = g_WaitVSync->edges;
    events.result = M_Step(input->single);
    events.sensed = events.result != M_RESUME && !m_Pause.both_cpu;
    if (events.result == M_WAIT && !m_Pause.both_cpu) {
        Wait_ResetFrame();
    }
    return events;
}

static void M_Sense(const M_EVENTS events)
{
    if (events.sensed) {
        m_Pause.input = *g_Input;
        Input_Keep(g_Input, false);
    }
}

// The battle keeps each input it reads, so the kept input is its last.
static RESULT M_Begin(SCENE)
{
    const SESSION *const session = g_Session;
    m_Pause.input = *g_InputKept;
    M_Sense(M_Start(session->cpu[0] && session->cpu[1], g_Input));
    return OK;
}

static void M_Update(void)
{
    const M_EVENTS events = M_Poll(g_Input);
    M_Sense(events);
    if (events.result != M_WAIT) {
        Gameplay_Resume(events.result == M_QUIT, &m_Pause.input);
        Scene_Notify(
            events.result == M_QUIT //
                ? SCENE_EVENT_ABORT_GAME
                : SCENE_EVENT_RESUME_GAME);
    }
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_Begin,
    .update = M_Update,
};
