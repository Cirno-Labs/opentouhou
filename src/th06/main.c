#include "th06/main.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/assets/translator/apply.h"
#include "th06/buttons.h"
#include "th06/data.h"
#include "th06/engine_config.h"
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
    char date[9] = "01/01/00";
    const time_t now = (time_t)Host_GetDate();
    const struct tm *const local = localtime(&now);
    if (local != nullptr) {
        strftime(date, sizeof(date), "%m/%d/%y", local);
    }
    Saves_SetDate(date);
}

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
    Result_Log(M_KeepDemo(), LOG_LEVEL_WARNING);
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
    .id = "th06",
    .title = "東方紅魔郷 ~ the Embodiment of Scarlet Devil",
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
