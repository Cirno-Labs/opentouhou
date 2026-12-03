#include "th04/program.h"

#include "th04/assets/data.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/present.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/hooks.h"
#include "th04/input.h"
#include "th04/saves.h"
#include "th04/screens/opening.h"
#include "th04/screens/selection.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/version.h"
#include "th04/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/assert.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
};

static const char *const m_Screens[] = {
    [OPENING_NONE] = "opening",          [OPENING_GAME] = "character selection",
    [OPENING_EXTRA] = "Extra selection", [OPENING_SCORES] = "high scores",
    [OPENING_MUSIC] = "music room",      [OPENING_DEMO] = "attract demo",
};

static struct {
    SESSION session;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
    TEXT_FONT font;
    ARENA arena;
    OPENING_ASSETS opening;
    SELECTION_ASSETS selection;
    uint64_t host_ticks;
    uint64_t serviced_time;
    bool initialized;
    bool session_initialized;
    bool scores_initialized;
    bool audio_initialized;
    bool arena_initialized;
    bool font_loaded;
    bool video_initialized;
    bool text_initialized;
    bool presentation_initialized;
    bool opening_started;
    bool selection_started;
} m_Program;

static void M_Shutdown(void)
{
    if (m_Program.selection_started) {
        Selection_End();
    }
    if (m_Program.opening_started) {
        Opening_End();
    }
    Wait_End(&m_Program.clock);
    if (m_Program.session_initialized
        && m_Program.session.program == PROGRAM_OPENING) {
        Session_EndOpening(&m_Program.session);
    }
    if (m_Program.presentation_initialized) {
        Present_Shutdown();
    }
    if (m_Program.text_initialized) {
        Text_ShutdownRam();
    }
    if (m_Program.video_initialized) {
        Video_Shutdown();
    }
    if (m_Program.font_loaded) {
        Fonts_Free(&m_Program.font);
    }
    if (m_Program.arena_initialized) {
        Arena_Free(&m_Program.arena);
    }
    if (m_Program.audio_initialized) {
        Audio_ShutdownDriver();
    }
    if (m_Program.scores_initialized) {
        Saves_Shutdown();
    }
    memset(&m_Program, 0, sizeof(m_Program));
}

static RESULT M_Load(void)
{
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.lives < 1
            || g_Settings.lives > 6 || g_Settings.bombs < 0
            || g_Settings.bombs > 2 || g_Settings.bgm < 0 || g_Settings.bgm > 2
            || g_Settings.sound_effects < 0 || g_Settings.sound_effects > 2,
        "Invalid TH04 settings");
    MUST(Settings_ImportOriginal(Shell_GetFiles(), Shell_GetUserFiles()));
    MUST(Data_MountArchives(Shell_GetFiles()));
    MUST(Saves_Init(Shell_GetFiles(), Shell_GetUserFiles()));
    m_Program.scores_initialized = true;
    MUST(Audio_InitDriver(
        Shell_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized()));
    m_Program.audio_initialized = true;
    Session_Init(&m_Program.session, &g_Settings);
    m_Program.session_initialized = true;
    Arena_Init(&m_Program.arena, "TH04 OP assets", 8 * 1024 * 1024);
    m_Program.arena_initialized = true;
    MUST(Fonts_Load(&m_Program.font));
    m_Program.font_loaded = true;
    MUST(Opening_Load(
        Shell_GetFiles(), &m_Program.font, &m_Program.session,
        Arena_Allocator(&m_Program.arena), &m_Program.opening));
    MUST(Selection_Load(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.arena),
        &m_Program.selection));
    Video_Init(&g_HeapAllocator);
    m_Program.video_initialized = true;
    Text_InitRam();
    m_Program.text_initialized = true;
    Palette_Init();
    Palette_Show();
    MUST(Present_Init());
    m_Program.presentation_initialized = true;
    Wait_Init(&m_Program.clock);
    Wait_Begin(&m_Program.clock, 0);
    m_Program.opening_started = true;
    MUST(Opening_Begin(
        &m_Program.opening, &m_Program.session, &m_Program.clock,
        &m_Program.input));
    m_Program.initialized = true;
    return OK;
}

static RESULT M_Init(void)
{
    ASSERT(!m_Program.initialized);
    const RESULT result = M_Load();
    if (!IS_OK(result)) {
        M_Shutdown();
    }
    return result;
}

static RESULT M_Drain(const INPUT_SAMPLE *const sample, bool *const quit)
{
    while (true) {
        if (m_Program.selection_started) {
            const SELECTION_EVENTS selection = Selection_Update(sample);
            if (!selection.complete) {
                *quit = false;
                return OK;
            }
            FAIL_IF(
                !selection.cancelled,
                "TH04 gameplay not connected after character selection");
            Selection_End();
            m_Program.selection_started = false;
            Opening_Return();
        }
        OPENING_EVENTS events;
        MUST(Opening_Update(sample, &events));
        if (events.action == OPENING_GAME || events.action == OPENING_EXTRA) {
            Session_PrepareSelection(
                &m_Program.session, events.action == OPENING_EXTRA);
            Selection_Begin(
                &m_Program.selection, &m_Program.opening.menu.picture,
                &m_Program.session, &m_Program.clock, &m_Program.input,
                g_HighScores->cleared);
            m_Program.selection_started = true;
            continue;
        }
        FAIL_IF(
            events.action != OPENING_NONE, "TH04 screen not connected: %s",
            m_Screens[events.action]);
        *quit = events.quit;
        return OK;
    }
}

static RESULT M_Advance(const INPUT_SAMPLE *const sample, bool *const quit)
{
    MUST(M_Drain(sample, quit));
    if (*quit) {
        return OK;
    }
    m_Program.host_ticks++;
    const uint64_t endpoint = m_Program.host_ticks / 60 * UINT64_C(1000000000)
        + m_Program.host_ticks % 60 * UINT64_C(1000000000) / 60;
    uint64_t deadline = Audio_GetNextServiceTime();
    while (deadline < endpoint) {
        FAIL_IF(
            deadline < m_Program.serviced_time,
            "TH04 sound deadline moved backward");
        MUST(Audio_Advance(deadline));
        m_Program.serviced_time = deadline;
        const uint64_t next = Audio_GetNextServiceTime();
        FAIL_IF(next <= deadline, "TH04 sound deadline did not advance");
        MUST(M_Drain(sample, quit));
        if (*quit) {
            return OK;
        }
        deadline = Audio_GetNextServiceTime();
    }
    MUST(Audio_Advance(endpoint));
    m_Program.serviced_time = endpoint;
    if (Wait_HostTick(&m_Program.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Program.clock);
        Text_AdvanceBlink();
    }
    return M_Drain(sample, quit);
}

static bool M_Tick(const void *const input)
{
    ASSERT(m_Program.initialized);
    bool quit = false;
    if (!Result_Log(M_Advance(input, &quit), LOG_LEVEL_ERROR)) {
        return false;
    }
    Present_Draw();
    return !quit;
}

const GAME_DESC g_GameDesc = {
    .id = "th04",
    .title = "東方幻想郷 ~ Lotus Land Story",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
