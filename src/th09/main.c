#include "th09/main.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/data.h"
#include "th09/game.h"
#include "th09/settings.h"
#include "th09/strings.h"
#include "th09/version.h"

#include "core/base/hook.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "stg/random.h"
#include "stg/translation.h"

#include <time.h>

static bool m_GameInitialized;

static RESULT M_Init(void)
{
    MUST(Data_Mount());
    Data_SetPatches(Host_GetPatches());
    Translation_Init(Host_GetPatches(), &g_TranslationGame);
    MUST(Anm_InitText(Translation_GetFont()));
    m_GameInitialized = true;
    MUST(Game_Init());
    // Seeds the RNG from the clock once, outside the ticks, as the original
    // seeds it at start. Replays restore their own seeds.
    START_STATE start = {
        .rng_seed = (uint16_t)time(nullptr),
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
    Anm_ShutdownText();
    Translation_Shutdown();
}

const GAME_DESC g_GameDesc = {
    .id = "th09",
    .title = "東方花映塚 ~ Phantasmagoria of Flower View",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 480,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .patch_game = &g_PatchGame,
    .data_files = g_DataArchives,
    .data_file_count = DATA_ARCHIVE_COUNT,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
