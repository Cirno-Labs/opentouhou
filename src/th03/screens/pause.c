#include "th03/screens/pause.h"

#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/input.h"

#include <string.h>

typedef enum {
    PAUSE_IDLE,
    PAUSE_RELEASE,
    PAUSE_COMMAND,
    PAUSE_RESUME_RELEASE,
    PAUSE_RESUME_FINISH,
    PAUSE_FADE,
} PAUSE_PHASE;

typedef struct {
    PAUSE_PHASE phase;
    PALETTE_FADE fade;
} PAUSE;

static PAUSE m_Pause;

static void M_Beep(void)
{
    Audio_ResetEffects();
    Audio_PlayEffect(21);
    Audio_UpdateEffects();
}

void Pause_Init(void)
{
    memset(&m_Pause, 0, sizeof(m_Pause));
}

void Pause_Begin(const bool both_cpu)
{
    if (both_cpu) {
        m_Pause.phase = PAUSE_FADE;
        Palette_BeginFade(&m_Pause.fade, PALETTE_BLACK_OUT, 1);
    } else {
        M_Beep();
        m_Pause.phase = PAUSE_RELEASE;
    }
}

PAUSE_RESULT Pause_Update(const uint16_t keys)
{
    switch (m_Pause.phase) {
    case PAUSE_IDLE:
        return PAUSE_RESUME;
    case PAUSE_RELEASE:
        if (keys == 0) {
            m_Pause.phase = PAUSE_COMMAND;
        }
        break;
    case PAUSE_COMMAND:
        if ((keys & GAME_KEY_Q) != 0) {
            m_Pause.phase = PAUSE_IDLE;
            return PAUSE_QUIT;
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
        return PAUSE_RESUME;
    case PAUSE_FADE:
        if (Palette_FadeVSync(&m_Pause.fade)) {
            m_Pause.phase = PAUSE_IDLE;
            return PAUSE_QUIT;
        }
        break;
    }
    return PAUSE_WAIT;
}
