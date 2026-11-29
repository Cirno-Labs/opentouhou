#include "th03/program.h"

#include "th03/assets/data.h"
#include "th03/assets/fonts.h"
#include "th03/assets/saves.h"
#include "th03/input.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    PROGRAM_VIEW view;
    WAIT_CLOCK clock;
    ARENA assets;
    MUSIC_ASSETS music;
    TEXT_FONT font;
} PROGRAM;

static const char *const m_DataFiles[] = { DATA_OPENING_ARCHIVE,
                                           DATA_BATTLE_ARCHIVE };
static PROGRAM m_Program;

static RESULT M_Init(void)
{
    memset(&m_Program, 0, sizeof(m_Program));
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.music < 0
            || g_Settings.music > 2 || g_Settings.keys < 0
            || g_Settings.keys > 2,
        "Invalid TH03 settings");
    Session_Init(&m_Program.view.session, &g_Settings);
    MUST(Data_MountArchives(Shell_GetFiles()));
    Arena_Init(&m_Program.assets, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Shell_GetFiles(), Arena_Allocator(&m_Program.assets),
        &m_Program.music));
    Result_Log(
        Saves_LoadUnlocks(
            Shell_GetFiles(), Shell_GetUserFiles(),
            &m_Program.view.session.characters_unlocked),
        LOG_LEVEL_WARNING);
    MUST(Fonts_Open(&m_Program.font));
    m_Program.view.initialized = true;
    return OK;
}

static bool M_Tick(const void *const input)
{
    const INPUT_FRAME frame = Input_Sense(input);
    if (!m_Program.view.initialized || (frame.single & GAME_KEY_CANCEL) != 0) {
        return false;
    }
    m_Program.view.ticks++;
    if (Wait_HostTick(&m_Program.clock)) {
        Wait_VSync(&m_Program.clock);
        m_Program.view.refreshes++;
    }
    return true;
}

static void M_Shutdown(void)
{
    Fonts_Close(&m_Program.font);
    Arena_Free(&m_Program.assets);
    memset(&m_Program, 0, sizeof(m_Program));
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = m_Program.view;
}

const GAME_DESC g_GameDesc = {
    .id = "th03",
    .title = "東方夢時空 ~ Phantasmagoria of Dim.Dream",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .settings_schema = &g_SettingsSchema,
    .settings = &g_Settings,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
