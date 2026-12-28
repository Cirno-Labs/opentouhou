#include "th095/main.h"

#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/data.h"
#include "th095/engine_config.h"
#include "th095/game.h"
#include "th095/progress.h"
#include "th095/saves.h"
#include "th095/settings.h"
#include "th095/sound.h"
#include "th095/strings.h"
#include "th095/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/text/translation.h"
#include "stg/random.h"

static bool m_GameInitialized;
static TRANSLATION *m_Translation;

static RESULT M_Init(void)
{
    EngineConfig_Load(Host_GetFiles());
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    EngineConfig_ApplyTranslation(m_Translation);
    Strings_Load(m_Translation);
    Translation_WarnUnused(m_Translation);
    MUST(Data_Mount());
    MUST(Anm_InitText(g_EngineConfig->text.font));
    Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
    Saves_Load();
    m_GameInitialized = true;
    MUST(Game_Init());
    START_STATE start = {
        .rng_seed = (uint16_t)Host_GetDate(),
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    Random_Seed(start.rng_seed);
    Settings_Set(&start.settings);
    Progress_Load();
    return OK;
}

static bool M_Tick(const void *const input)
{
    const bool running = Game_Tick(input);
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Sound_Update();
    return running;
}

static void M_Shutdown(void)
{
    if (m_GameInitialized) {
        Game_Shutdown();
        m_GameInitialized = false;
    }
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Saves_Free();
    Sound_Shutdown();
    Anm_ShutdownText();
    Strings_Free();
    Translation_Free(m_Translation);
    m_Translation = nullptr;
    EngineConfig_Free();
}

const GAME_DESC g_GameDesc = {
    .id = "th095",
    .title = "東方文花帖 ~ Shoot the Bullet",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 480,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = g_DataArchives,
    .data_file_count = DATA_ARCHIVE_COUNT,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
