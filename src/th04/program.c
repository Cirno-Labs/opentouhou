#include "th04/program.h"

#include "th04/session.h"
#include "th04/settings.h"
#include "th04/version.h"

static const char *const m_DataFiles[] = { "幻想郷ED.DAT", "東方幻想.郷" };

static const INPUT_SCHEMA m_InputSchema = { .size = 1, .players = 1 };

static SESSION m_Session;
static bool m_Initialized;

static RESULT M_Init(void)
{
    FAIL_IF(
        g_Settings.rank < 0 || g_Settings.rank > 3 || g_Settings.lives < 1
            || g_Settings.lives > 6 || g_Settings.bombs < 0
            || g_Settings.bombs > 2 || g_Settings.bgm < 0 || g_Settings.bgm > 2
            || g_Settings.sound_effects < 0 || g_Settings.sound_effects > 2,
        "Invalid TH04 settings");
    Session_Init(&m_Session, &g_Settings);
    m_Initialized = true;
    LOG_INFO("TH04 host initialized; title and gameplay are not implemented");
    return OK;
}

static bool M_Tick(const void *const input)
{
    return false;
}

static void M_Shutdown(void)
{
    if (m_Initialized) {
        Session_EndOpening(&m_Session);
        m_Initialized = false;
    }
}

const GAME_DESC g_GameDesc = {
    .id = "th04",
    .title = "東方幻想郷 ~ Lotus Land Story",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &m_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
