#include "th03/program.h"

#include "th03/assets/data.h"
#include "th03/assets/fonts.h"
#include "th03/assets/opening.h"
#include "th03/assets/saves.h"
#include "th03/display/palette.h"
#include "th03/display/present.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/hooks.h"
#include "th03/input.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    PROGRAM_VIEW view;
    WAIT_CLOCK clock;
    bool started;
    ARENA assets;
    MUSIC_ASSETS music;
    TEXT_FONT font;
    OPENING_ASSETS opening;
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
    MUST(Opening_LoadAssets(
        Shell_GetFiles(), &m_Program.font, Arena_Allocator(&m_Program.assets),
        &m_Program.opening));
    Video_Init(Arena_Allocator(&m_Program.assets));
    Palette_Init();
    Palette_Show();
    Text_InitRam();
    MUST(Present_Init());
    m_Program.view.initialized = true;
    return OK;
}

static bool M_Tick(const void *const input)
{
    const INPUT_FRAME frame = Input_Sense(input);
    if (!m_Program.view.initialized) {
        return false;
    }
    if (!m_Program.started) {
        Hooks_CallOnStart(&m_Program.view.session);
        Opening_Begin(
            &m_Program.opening, &m_Program.view.session, &m_Program.clock);
        m_Program.view.program = PROGRAM_OPENING;
        m_Program.started = true;
    }
    m_Program.view.ticks++;
    if (Wait_HostTick(&m_Program.clock)) {
        Hooks_CallOnVSync();
        Wait_VSync(&m_Program.clock);
        Text_VSync();
    }
    const OPENING_EVENTS events = Opening_Update(&frame, true);
    if (events.sensed) {
        m_Program.view.input = frame;
        m_Program.view.input.single |= frame.players[0];
    }
    if (events.action != OPENING_NONE) {
        m_Program.view.action = events.action;
    }
    g_Settings = m_Program.view.session.options;
    if (events.quit) {
        Shell_RequestSaveSettings();
    }
    Present_Draw();
    return !events.quit;
}

static void M_Shutdown(void)
{
    Present_Close();
    Fonts_Close(&m_Program.font);
    Arena_Free(&m_Program.assets);
    memset(&m_Program, 0, sizeof(m_Program));
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = m_Program.view;
    if (m_Program.started) {
        out->opening = Opening_GetView();
    }
    out->refreshes = m_Program.clock.edges;
    out->count1 = m_Program.clock.count1;
    out->count2 = m_Program.clock.count2;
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
