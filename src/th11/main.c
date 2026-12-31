#include "th11/main.h"

#include "th11/anm.h"
#include "th11/assets/translator/apply.h"
#include "th11/buttons.h"
#include "th11/data.h"
#include "th11/engine_config.h"
#include "th11/game.h"
#include "th11/hint.h"
#include "th11/loading.h"
#include "th11/random.h"
#include "th11/saves.h"
#include "th11/scenes/music_room.h"
#include "th11/scenes/pause.h"
#include "th11/scenes/replays.h"
#include "th11/scenes/scores.h"
#include "th11/scenes/title.h"
#include "th11/settings.h"
#include "th11/sound.h"
#include "th11/strings.h"
#include "th11/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "stg/replay_files.h"

static bool m_GameInitialized;
static TRANSLATION *m_Translation;
static bool m_ResetResources;

static void M_Reset(void *const arg, void *const data)
{
    m_ResetResources = true;
}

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
    EngineConfig_ApplyTranslation(m_Translation);
    Strings_Load(m_Translation);
    Translator_Init(m_Translation);
    Translation_WarnUnused(m_Translation);
    MUST(Data_Mount());
    MUST(Anm_InitText(g_EngineConfig->text.font));
    Title_Reset();
    Scores_Reset();
    Replays_Reset();
    M_KeepDemos();
    Result_Log(MusicRoom_Load(), LOG_LEVEL_WARNING);
    Saves_Load();
    Hint_Load();
    const uint16_t seed = (uint16_t)Host_GetWallClock();
    START_STATE start = {
        .rng_seed = seed,
        .effect_rng_seed = seed,
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    Random_Seed(start.rng_seed);
    Random_SeedEffects(start.effect_rng_seed);
    Settings_Set(&start.settings);
    MUST(Hook_Subscribe(GAME_EVENT_RESET, M_Reset, nullptr));
    m_ResetResources = false;
    Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
    m_GameInitialized = true;
    MUST(Game_Init());
    MUST(Loading_Register());
    return OK;
}

static bool M_Tick(const void *const input)
{
    Scores_UpdateDates();
    Pause_UpdateDates();
    bool running = Game_Tick(input);
    if (m_ResetResources) {
        m_ResetResources = false;
        Sound_Shutdown();
        Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
        if (running) {
            running = Result_Log(Loading_Register(), LOG_LEVEL_ERROR);
        }
    }
    Saves_ScanReplays();
    Sound_Update();
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Result_Log(Hint_Write(), LOG_LEVEL_WARNING);
    return running;
}

static void M_Shutdown(void)
{
    Hook_Unsubscribe(GAME_EVENT_RESET, M_Reset, nullptr);
    m_ResetResources = false;
    Sound_Shutdown();
    if (m_GameInitialized) {
        Game_Shutdown();
        m_GameInitialized = false;
    }
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Result_Log(Hint_Write(), LOG_LEVEL_WARNING);
    Saves_Free();
    ReplayFiles_Clear();
    MusicRoom_Free();
    Hint_Free();
    Anm_ShutdownText();
    Strings_Free();
    Translator_Free();
    Translation_Free(m_Translation);
    m_Translation = nullptr;
    EngineConfig_Free();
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
