#include "th08/main.h"

#include "th08/anm.h"
#include "th08/buttons.h"
#include "th08/data.h"
#include "th08/game.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scenes/gameplay.h"
#include "th08/scenes/title.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"
#include "th08/strings.h"
#include "th08/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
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
    char date[6] = "01/01";
    const time_t now = time(nullptr);
    const struct tm *const local = localtime(&now);
    if (local != nullptr) {
        strftime(date, sizeof(date), "%m/%d", local);
    }
    Saves_SetDate(date);
}

// Keeps the demo replays of the title for playback, as the saves keep the
// user's replays. The original plays no demo whose file is missing.
static void M_KeepDemos(void)
{
    for (int32_t i = 0; i < TITLE_DEMO_COUNT; i++) {
        const char *const path = Title_GetDemoPath(i);
        READER reader;
        if (!Result_Log(
                Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
                LOG_LEVEL_WARNING)) {
            continue;
        }
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        if (Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING)) {
            ReplayFiles_Add(path, data, size);
        } else if (data != nullptr) {
            Allocator_Free(&g_HeapAllocator, data, size);
        }
        Reader_Close(&reader);
    }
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
    M_KeepDemos();
    Playfield_Reset();
    Progress_Reset();
    Gameplay_Reset();
    Replay_Reset();
    Session_Reset();
    Progress_LoadPlayStats();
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
    return OK;
}

static bool M_Tick(const void *const input)
{
    M_SetDate();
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
    .id = "th08",
    .title = "東方永夜抄 ~ Imperishable Night",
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
