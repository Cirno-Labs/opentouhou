#include "th05/scenes/opening.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/scenes/music_room.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

static struct {
    bool begun;
    bool audio_started;
    bool failed;
} m_Opening;

static RESULT M_StartSound(void)
{
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options));
    m_Opening.audio_started = true;
    if (!g_Session->logo_shown) {
        Scene_Notify(SCENE_EVENT_OPEN_LOGO);
    } else {
        Scene_Notify(SCENE_EVENT_OPEN_TITLE);
    }
    return OK;
}

// Ends MAINE's audio and saves processes after its name entry or verdict,
// and restarts the generator as OP's process starts it.
static void M_ReturnFromEnding(void)
{
    HighScores_EndProcess();
    Audio_EndProcess();
    Random_Reset();
}

// Starts the display as OP's process does: both pages cleared, page 0
// shown and accessed, and no scroll left over from MAIN.
static void M_StartGraphics(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}

static RESULT M_Begin(const SCENE from)
{
    Input_Clear();
    if (from == SCENE_NAME_ENTRY || from == SCENE_VERDICT) {
        M_ReturnFromEnding();
    }
    ASSERT(!m_Opening.begun);
    const OPENING_ASSETS *const assets = &g_Assets->opening;
    memset(&m_Opening, 0, sizeof(m_Opening));
    m_Opening.begun = true;
    M_StartGraphics();
    HighScores_BeginProcess(PROGRAM_OPENING);
    MusicRoom_BeginProcess();
    Text_Clear(TEXT_WHITE);
    Text_SetFont(assets->font);
    Text_SetGaiji(assets->gaiji);
    if (!g_Session->options.setup_complete) {
        Scene_Notify(SCENE_EVENT_OPEN_SETUP);
        return OK;
    }
    const RESULT result = M_StartSound();
    m_Opening.failed = !IS_OK(result);
    return result;
}

static void M_Update(void)
{
    if (!m_Opening.failed && !m_Opening.audio_started) {
        m_Opening.failed = !Result_Log(M_StartSound(), LOG_LEVEL_ERROR);
    } else if (!m_Opening.failed) {
        Scene_Notify(SCENE_EVENT_OPEN_TITLE);
    }
    if (m_Opening.failed) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static void M_End(const SCENE next)
{
    if (m_Opening.begun) {
        Text_SetFont(nullptr);
        Text_SetGaiji(nullptr);
        if (m_Opening.audio_started) {
            Audio_EndProcess();
        }
        HighScores_EndProcess();
        MusicRoom_EndProcess();
        memset(&m_Opening, 0, sizeof(m_Opening));
    }
    Wait_EndProgram();
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
