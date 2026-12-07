#include "th06/main.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/game.h"
#include "th06/replay.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/scenes/title.h"
#include "th06/settings.h"
#include "th06/sound.h"
#include "th06/strings.h"
#include "th06/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/patch.h"
#include "core/vfs.h"
#include "stg/note.h"
#include "stg/random.h"
#include "stg/replay_files.h"
#include "stg/translation.h"

#include <time.h>

static bool m_GameInitialized;

static void M_SetDate(void)
{
    char date[9] = "01/01/00";
    const time_t now = time(nullptr);
    const struct tm *const local = localtime(&now);
    if (local != nullptr) {
        strftime(date, sizeof(date), "%m/%d/%y", local);
    }
    Saves_SetDate(date);
}

// Keeps the demo replay of the title for playback, as the saves keep the
// user's replays.
static RESULT M_KeepDemo(void)
{
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), TITLE_DEMO_PATH, VFS_IN_MEMORY, &reader));
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result, TITLE_DEMO_PATH);
    ReplayFiles_Add(TITLE_DEMO_PATH, data, size);
    return OK;
}

static RESULT M_Init(void)
{
    MUST(Data_Mount());
    Data_SetPatches(Host_GetPatches());
    Translation_Init(Host_GetPatches(), &g_TranslationGame);
    if (Patch_ChangesGameplay(Host_GetPatches())) {
        LOG_INFO("The patches change gameplay, so replays are not saved");
        Saves_RefuseReplays(true);
    }
    MUST(Anm_InitText(Translation_GetFont()));
    Note_Init(Host_GetPatches());
    Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
    Saves_Load();
    Result_Log(M_KeepDemo(), LOG_LEVEL_WARNING);
    m_GameInitialized = true;
    MUST(Game_Init());
    // Seeds the gameplay RNG from the clock once, outside the ticks, as the
    // original seeds it at start. Replays restore their own seeds.
    START_STATE start = {
        .rng_seed = (uint16_t)time(nullptr),
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    Random_Seed(start.rng_seed);
    Settings_Set(&start.settings);
    Result_Log(
        Gfx_SetScreen16Bit(g_Settings->color == SETTINGS_COLOR_16),
        LOG_LEVEL_WARNING);
    Ascii_EnableBackgroundCapture(true);
    return OK;
}

static bool M_Tick(const void *const input)
{
    M_SetDate();
    if (!Scene_IsStarted()) {
        if (!Result_Log(
                Anm_LoadSurface(0, "data/title/th06logo.jpg"),
                LOG_LEVEL_ERROR)) {
            return false;
        }
        Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
        Anm_FreeSurface(0);
    }
    const bool running = Game_Tick(input);
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Saves_ScanReplays();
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
    ReplayFiles_Clear();
    Sound_Shutdown();
    Note_Shutdown();
    Anm_ShutdownText();
    Translation_Shutdown();
}

const GAME_DESC g_GameDesc = {
    .id = "th06",
    .title = "東方紅魔郷 ~ the Embodiment of Scarlet Devil",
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
