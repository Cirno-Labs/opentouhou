#include "th11/main.h"

#include "th11/buttons.h"
#include "th11/data.h"
#include "th11/game.h"
#include "th11/random.h"
#include "th11/settings.h"
#include "th11/version.h"

#include "core/base/hook.h"
#include "core/host.h"

static bool m_GameInitialized;

static RESULT M_Init(void)
{
    MUST(Data_Mount());
    MUST(Game_Init());
    m_GameInitialized = true;
    const uint16_t seed = (uint16_t)Host_GetDate();
    START_STATE start = {
        .rng_seed = seed,
        .effect_rng_seed = seed,
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    Random_Seed(start.rng_seed);
    Random_SeedEffects(start.effect_rng_seed);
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
    .id = "th11",
    .title = "東方地霊殿 ~ Subterranean Animism",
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
