#include "th01/program.h"

#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/state.h"
#include "th01/assets/translator/apply.h"
#include "th01/audio.h"
#include "th01/display/text.h"
#include "th01/display/video.h"
#include "th01/gameplay.h"
#include "th01/high_scores.h"
#include "th01/input.h"
#include "th01/scene.h"
#include "th01/scenes/title.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/strings.h"
#include "th01/version.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "pc98/present.h"
#include "pc98/translator/image.h"
#include "pc98/zun/logo1.h"

#include <string.h>

#define M_ASSET_CAPACITY (64 * 1024 * 1024)

static_assert(HOST_TICK_RATE == 60);

static const char *const m_DataFiles[] = { "TOUHOU.DAT" };
static ARENA m_Arena;

static PROGRAM_ASSETS m_Assets;
const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static TRANSLATION *m_Translation;
static bool m_Initialized;

// Holds the [midi] section of config.ini.
static MIDI_SETTINGS m_MidiSettings;

static RESULT M_ImportSettings(VFS *const files)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(files, Host_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
}

static RESULT M_LoadAssets(void)
{
    VFS *const files = Host_GetFiles();
    RESULT result = OK;
    if (IS_OK(result)) {
        Result_Log(M_ImportSettings(files), LOG_LEVEL_WARNING);
        result = Logo1_Load(files, Arena_Allocator(&m_Arena), &m_Assets.logo);
    }
    if (IS_OK(result)) {
        result = Data_MountArchive(files);
    }
    TEXT_FONT font = {};
    if (IS_OK(result)) {
        result = FontAssets_Load(&font);
    }
    if (IS_OK(result)) {
        result = TitleAssets_Load(
            files, &font, Arena_Allocator(&m_Arena), &m_Assets.title);
    }
    if (IS_OK(result)) {
        result = OptionsAssets_Load(
            &font, Arena_Allocator(&m_Arena), &m_Assets.options);
    }
    if (IS_OK(result)) {
        result = GameplayAssets_Load(
            files, &font, Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    }
    if (IS_OK(result)) {
        Result_Log(HighScores_Load(), LOG_LEVEL_WARNING);
        result = NameEntryAssets_Load(
            files, &font, g_HighScores, Arena_Allocator(&m_Arena),
            &m_Assets.name_entry);
    }
    if (IS_OK(result)) {
        result = EndingAssets_Load(
            files, &font, Arena_Allocator(&m_Arena), &m_Assets.ending);
    }
    FontAssets_Free(&font);
    return result;
}

static RESULT M_Init(void)
{
    m_Initialized = false;
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    Strings_Load(m_Translation);
    TranslatorImage_Use(Host_GetFiles(), TRANSLATION_PATH);
    Arena_Create(&m_Arena, "TH01 assets", M_ASSET_CAPACITY);
    MUST(M_LoadAssets());
    MUST(Translator_Apply(&m_Assets));
    Translation_WarnUnused(m_Translation);
    Video_Init(Arena_Allocator(&m_Arena));
    Text_InitRam();
    Wait_BeginApplication();
    Input_ClearIntro();
    Menu_SetStrategy(&g_TitleMenu);
    Session_Init();
    const GAMEPLAY_ASSETS *const gameplay = &m_Assets.gameplay;
    MUST(Audio_InitDriver(
        Arena_Allocator(&m_Arena), gameplay->music.songs, MUSIC_SONG_COUNT,
        &gameplay->effects));
    Audio_InitMidi(&m_MidiSettings, Host_GetFiles());
    Gameplay_Init(Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    MUST(Scene_Register(SCENE_LOGO, nullptr));
    MUST(Present_Init());
    m_Initialized = true;
    return OK;
}

static void M_Save(void)
{
    if (m_Initialized) {
        Result_Log(HighScores_FlushSaves(), LOG_LEVEL_WARNING);
    }
}

static bool M_Tick(const void *const input)
{
    const INPUT_SAMPLE *const sample = input;
    if (sample->frame_microseconds < sample->origin_microseconds) {
        LOG_ERROR("TH01 audio clock precedes its origin");
        return false;
    }
    const uint64_t elapsed =
        sample->frame_microseconds - sample->origin_microseconds;
    INPUT_BINDING key;
    const bool key_pressed = Host_GetKeyPress(&key);
    const bool reference_edge = Wait_HostTick();
    Input_Store(input);
    Input_LatchIntro(g_InputSample, key_pressed ? &key : nullptr);
    if (reference_edge) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
    }
    if (!Result_Log(Audio_Advance(elapsed * 1000), LOG_LEVEL_ERROR)) {
        return false;
    }
    if (reference_edge) {
        Wait_VSync();
    }
    const bool running = Scene_Update();
    if (running) {
        const bool shown = Scene_IsOpen(SCENE_GAMEPLAY) && g_Text->visible;
        const PRESENT_SCANOUT text = shown ? Text_Scanout : nullptr;
        Present_Draw(Video_Scanout, text);
    }
    M_Save();
    return running;
}

static void M_Shutdown(void)
{
    M_Save();
    Scene_Shutdown();
    m_Initialized = false;
    Audio_InitMidi(nullptr, nullptr);
    Audio_ShutdownDriver();
    Present_Shutdown();
    Gameplay_Shutdown();
    Arena_Free(&m_Arena);
    Text_ShutdownRam();
    Video_Shutdown();
    memset(&m_Assets, 0, sizeof(m_Assets));
    Strings_Free();
    TranslatorImage_Use(nullptr, nullptr);
    Translation_Free(m_Translation);
    m_Translation = nullptr;
}

static void M_LoadSettings(const INI *const ini)
{
    Settings_Load(ini);
    MidiSynth_LoadSettings(ini, &m_MidiSettings);
}

const GAME_DESC g_GameDesc = {
    .id = "th01",
    .title = "東方靈異伝 ~ Highly Responsive to Prayers",
    .version = GAME_VERSION,
    .logical_width = VIDEO_WIDTH,
    .logical_height = VIDEO_HEIGHT,
    .input_schema = &g_InputSchema,
    .load_settings = M_LoadSettings,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = 1,
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
