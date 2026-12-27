#include "th095/main.h"

#include "th095/buttons.h"
#include "th095/data.h"
#include "th095/game.h"
#include "th095/settings.h"
#include "th095/version.h"

#include "core/base/hook.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "stg/random.h"

static bool m_GameInitialized;

static RESULT M_Init(void)
{
    MUST(Data_Mount());
    m_GameInitialized = true;
    MUST(Game_Init());
    START_STATE start = {
        .rng_seed = (uint16_t)Host_GetDate(),
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    Random_Seed(start.rng_seed);
    Settings_Set(&start.settings);
    return OK;
}

static bool M_Tick(const void *const input)
{
    return Game_Tick(input);
}

static void M_Shutdown(void)
{
    if (m_GameInitialized) {
        Game_Shutdown();
        m_GameInitialized = false;
    }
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
