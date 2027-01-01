#include "th07/main.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/assets/translator/apply.h"
#include "th07/buttons.h"
#include "th07/data.h"
#include "th07/engine_config.h"
#include "th07/game.h"
#include "th07/game_time.h"
#include "th07/playfield.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scenes/gameplay.h"
#include "th07/scenes/title.h"
#include "th07/session.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/strings.h"
#include "th07/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "midi/synth.h"
#include "stg/note.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <time.h>

static bool m_GameInitialized;
static TRANSLATION *m_Translation;
static MIDI_SETTINGS m_MidiSettings;

static void M_SetDate(void)
{
    char date[6] = "01/01";
    const time_t now = (time_t)Host_GetDate();
    const struct tm *const local = localtime(&now);
    if (local != nullptr) {
        strftime(date, sizeof(date), "%m/%d", local);
    }
    Saves_SetDate(date);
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
    Note_Init(&g_EngineConfig->notes, g_EngineConfig->text.font);
    Result_Log(Sound_Init(), LOG_LEVEL_WARNING);
    Sound_InitMidi(&m_MidiSettings);
    Saves_Load();
    M_KeepDemos();
    Gameplay_Reset();
    Playfield_Reset();
    Progress_Reset();
    Replay_Reset();
    Session_Reset();
    GameTime_Reset();
    Progress_LoadPlayStats();
    m_GameInitialized = true;
    MUST(Game_Init());
    START_STATE start = {
        .rng_seed = (uint16_t)Host_GetDate(),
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
    const CHAIN_RUN warmup = Game_WarmUp(input);
    bool running;
    if (warmup == CHAIN_RUN_RESET) {
        Game_Shutdown();
        running = Result_Log(Game_Init(), LOG_LEVEL_ERROR);
    } else {
        running = warmup != CHAIN_RUN_QUIT && Game_Tick(input);
    }
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Saves_ScanReplays();
    Sound_Update();
    return running;
}

static void M_Shutdown(void)
{
    if (m_GameInitialized) {
        Progress_Save();
        Game_Shutdown();
        m_GameInitialized = false;
    }
    Result_Log(Saves_Write(), LOG_LEVEL_WARNING);
    Saves_Free();
    ReplayFiles_Clear();
    Sound_Shutdown();
    Note_Shutdown();
    Anm_ShutdownText();
    Strings_Free();
    Translator_Free();
    Translation_Free(m_Translation);
    m_Translation = nullptr;
    EngineConfig_Free();
}

static void M_LoadSettings(const INI *const ini)
{
    Settings_Load(ini);
    MidiSynth_LoadSettings(ini, &m_MidiSettings);
}

const GAME_DESC g_GameDesc = {
    .id = "th07",
    .title = "東方妖々夢 ~ Perfect Cherry Blossom",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 480,
    .input_schema = &g_InputSchema,
    .load_settings = M_LoadSettings,
    .save_settings = Settings_Save,
    .data_files = g_DataArchives,
    .data_file_count = DATA_ARCHIVE_COUNT,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
