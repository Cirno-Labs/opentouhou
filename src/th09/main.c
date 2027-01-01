#include "th09/main.h"

#include "th09/anm.h"
#include "th09/assets/translator/apply.h"
#include "th09/buttons.h"
#include "th09/data.h"
#include "th09/engine_config.h"
#include "th09/game.h"
#include "th09/network.h"
#include "th09/progress.h"
#include "th09/saves.h"
#include "th09/scenes/gameplay.h"
#include "th09/scenes/title.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/strings.h"
#include "th09/version.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/sdl.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "midi/synth.h"
#include "stg/note.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <time.h>

static bool m_GameInitialized;
static TRANSLATION *m_Translation;
static MIDI_SETTINGS m_MidiSettings;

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
    Progress_Reset();
    Gameplay_Reset();
    Progress_Load();
    Session_Reset();
    m_GameInitialized = true;
    MUST(Game_Init());
    const time_t now = (time_t)Host_GetDate();
    const struct tm *const local = localtime(&now);
    const uint32_t date = local != nullptr
        ? (uint32_t)(local->tm_year + 1900) * 10000
            + (uint32_t)(local->tm_mon + 1) * 100 + (uint32_t)local->tm_mday
        : 20000101;
    START_STATE start = {
        .date = date,
        .rng_seed = (uint16_t)Host_GetDate(),
        .settings = *g_Settings,
    };
    Hook_Call(GAME_EVENT_START, &start);
    char date_text[9];
    snprintf(
        date_text, sizeof(date_text), "%.2u/%.2u/%.2u",
        start.date / 10000 % 100, start.date / 100 % 100, start.date % 100);
    Saves_SetDate(date_text);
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
    .id = "th09",
    .title = "東方花映塚 ~ Phantasmagoria of Flower View",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 480,
    .input_schema = &g_InputSchema,
    .load_settings = M_LoadSettings,
    .save_settings = Settings_Save,
    .data_files = g_DataArchives,
    .data_file_count = DATA_ARCHIVE_COUNT,
    .options = &g_NetworkOptions,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
