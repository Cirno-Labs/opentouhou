#include "th10/main.h"

#include "th10/anm.h"
#include "th10/buttons.h"
#include "th10/data.h"
#include "th10/engine_config.h"
#include "th10/game.h"
#include "th10/saves.h"
#include "th10/scenes/title.h"
#include "th10/settings.h"
#include "th10/sound.h"
#include "th10/strings.h"
#include "th10/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <time.h>

static bool m_GameInitialized;
static TRANSLATION *m_Translation;

// Keeps the demo replays of th10.dat for playback, as the saves keep the
// user's replays.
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
    EngineConfig_Load(Host_GetFiles());
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    Strings_Load(m_Translation);
    Translation_WarnUnused(m_Translation);
    MUST(Data_Mount());
    MUST(Anm_InitText(g_EngineConfig->text.font));
    Saves_Load();
    M_KeepDemos();
    Saves_SetDate((uint32_t)time(nullptr));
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
    Anm_ShutdownText();
    Strings_Free();
    Translation_Free(m_Translation);
    m_Translation = nullptr;
    EngineConfig_Free();
}

const GAME_DESC g_GameDesc = {
    .id = "th10",
    .title = "東方風神録 ~ Mountain of Faith",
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
