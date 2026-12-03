#include "th04/program.h"

#include "th04/assets/data.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/present.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/hooks.h"
#include "th04/random.h"
#include "th04/saves.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/version.h"

#include "core/audio/device.h"

#include <string.h>

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_GAME_ARCHIVE,
};

static SESSION m_Session;
static WAIT_CLOCK m_Clock;
static INPUT_FRAME m_Input;
static bool m_Initialized;
static uint64_t m_HostTicks;

static RESULT M_Init(void)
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
    Saves_BeginProcess(PROGRAM_OPENING);
    const RESULT driver = Audio_InitDriver(
        Shell_GetFiles(), PMD_BOARD_86, false, Audio_IsInitialized());
    if (!IS_OK(driver)) {
        Saves_Shutdown();
        return driver;
    }
    const RESULT sound = Audio_BeginProcess(PROGRAM_OPENING, &g_Settings);
    if (!IS_OK(sound)) {
        Audio_ShutdownDriver();
        Saves_Shutdown();
        return sound;
    }
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Init();
    Palette_Show();
    const RESULT presentation = Present_Init();
    if (!IS_OK(presentation)) {
        Text_ShutdownRam();
        Video_Shutdown();
        Audio_ShutdownDriver();
        Saves_Shutdown();
        return presentation;
    }
    Session_Init(&m_Session, &g_Settings);
    Wait_Init(&m_Clock);
    Wait_Begin(&m_Clock, 0);
    memset(&m_Input, 0, sizeof(m_Input));
    m_HostTicks = 0;
    m_Initialized = true;
    LOG_INFO(
        "TH04 host initialized; opening flow and gameplay are not connected");
    return OK;
}

static bool M_Tick(const void *const input)
{
    m_HostTicks++;
    const uint64_t elapsed = m_HostTicks / 60 * UINT64_C(1000000000)
        + m_HostTicks % 60 * UINT64_C(1000000000) / 60;
    if (!Result_Log(Audio_Advance(elapsed), LOG_LEVEL_ERROR)) {
        return false;
    }
    Input_Reset(&m_Input, input);
    const bool edge = Wait_HostTick(&m_Clock);
    if (edge) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Clock);
        Text_AdvanceBlink();
    }
    Present_Draw();
    return !edge;
}

static void M_Shutdown(void)
{
    if (m_Initialized) {
        Wait_End(&m_Clock);
        Session_EndOpening(&m_Session);
        Audio_ShutdownDriver();
        Saves_Shutdown();
        Present_Shutdown();
        Text_ShutdownRam();
        Video_Shutdown();
        m_Initialized = false;
    }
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

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = (PROGRAM_VIEW) {
        .session = m_Session,
        .input = m_Input,
        .clock = m_Clock,
        .random_seed = g_Random->seed,
        .random_cursor = g_Random->cursor,
    };
}
