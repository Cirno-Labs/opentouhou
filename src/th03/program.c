#include "th03/program.h"

#include "th03/assets/loaders/cutscene.h"
#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/font_assets.h"
#include "th03/assets/loaders/gameplay.h"
#include "th03/assets/state.h"
#include "th03/assets/translator/apply.h"
#include "th03/audio.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/high_scores.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/scenes/title.h"
#include "th03/settings.h"
#include "th03/strings.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/text/translation.h"
#include "pc98/pmd/output.h"
#include "pc98/present.h"
#include "pc98/translator/image.h"
#include "pc98/zun/logo1.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    PROGRAM_KIND program;
    bool initialized;
    bool started;
    PMD *pmd;
    PMD_OUTPUT *audio;
} PROGRAM;

static const char *const m_DataFiles[] = {
    DATA_OPENING_ARCHIVE,
    DATA_BATTLE_ARCHIVE,
    "TOUHOU.DAT",
};

static PROGRAM m_Program;
static ARENA m_Arena;
static PROGRAM_ASSETS m_Assets;
static TRANSLATION *m_Translation;

// Holds the [midi] section of config.ini.
static MIDI_SETTINGS m_MidiSettings;

const PROGRAM_KIND *const g_ProgramKind = &m_Program.program;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static RESULT M_ImportSettings(void)
{
    SETTINGS settings = *g_Settings;
    MUST(Settings_ImportOriginal(
        Host_GetFiles(), Host_GetUserFiles(), &settings));
    Settings_Set(&settings);
    return OK;
}

static RESULT M_Init(void)
{
    memset(&m_Program, 0, sizeof(m_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    Wait_BeginApplication();
    Input_Clear();
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    FAIL_IF(
        g_Settings->difficulty < DIFFICULTY_EASY
            || g_Settings->difficulty > DIFFICULTY_LUNATIC
            || g_Settings->music < 0 || g_Settings->music > 2
            || g_Settings->keys < 0 || g_Settings->keys > 2,
        "Invalid TH03 settings");
    MUST(Translation_Load(
        Host_GetFiles(), TRANSLATION_PATH, &g_HeapAllocator, &m_Translation));
    Strings_Load(m_Translation);
    TranslatorImage_Use(Host_GetFiles(), TRANSLATION_PATH);
    MUST(Data_MountArchives(Host_GetFiles()));
    Result_Log(M_ImportSettings(), LOG_LEVEL_WARNING);
    Session_Init();
    Arena_Create(&m_Arena, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.music));
    MUST(Pmd_Create(
        m_Assets.music.effects, PMD_BOARD_86, 0, Arena_Allocator(&m_Arena),
        &m_Program.pmd));
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Open(Arena_Allocator(&m_Arena), &m_Program.audio),
            LOG_LEVEL_WARNING);
    }
    Audio_InitEffects(m_Program.pmd);
    MUST(FontAssets_Load(&m_Assets.font));
    MUST(
        Logo1_Load(Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.logo));
    MUST(TitleAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.title));
    MUST(SelectAssets_Load(
        Host_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.select));
    MUST(StageIntroAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.stage_intro));
    MUST(GameplayAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.battle));
    MUST(HighScoresAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.scores));
    MUST(WinnerAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.winner));
    MUST(GameOverAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.game_over));
    MUST(CutsceneAssets_Load(
        Host_GetFiles(), &m_Assets.font, m_Assets.title.gaiji,
        Arena_Allocator(&m_Arena), &m_Assets.cutscenes));
    MUST(EndingAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.ending));
    MUST(MusicRoomAssets_Load(
        Host_GetFiles(), &m_Assets.font, Arena_Allocator(&m_Arena),
        &m_Assets.music_room));
    MUST(Translator_Apply(m_Translation, Arena_Allocator(&m_Arena), &m_Assets));
    Translation_WarnUnused(m_Translation);
    Video_Init(Arena_Allocator(&m_Arena));
    Palette_Bind(Video_SetDac);
    Random_Init(RANDOM_RING_END_ZERO);
    Menu_SetStrategy(&g_TitleMenu);
    Palette_Show();
    Text_InitRam();
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

static PROGRAM_KIND M_Kind(const SCENE scene)
{
    if (scene == SCENE_NONE || scene == SCENE_LOGO) {
        return PROGRAM_STARTUP;
    }
    switch (scene) {
    case SCENE_OPENING:
    case SCENE_TITLE:
    case SCENE_SELECT:
    case SCENE_MUSIC_ROOM:
        return PROGRAM_OPENING;
    case SCENE_BATTLE:
    case SCENE_PAUSE:
        return PROGRAM_MAIN;
    default:
        return PROGRAM_MAINL;
    }
}

static void M_Enter(const SCENE from)
{
    const PROGRAM_KIND program = M_Kind(g_SceneStack->scenes[0]);
    if (program != M_Kind(from)) {
        Wait_BeginProgram();
        Input_Clear();
    }
    m_Program.program = program;
}

static bool M_Start(void)
{
    const SCENE first = g_Session->logo_shown ? SCENE_OPENING : SCENE_LOGO;
    return Result_Log(Scene_Register(first, M_Enter), LOG_LEVEL_ERROR);
}

static bool M_Tick(const void *const input)
{
    Input_Store(input);
    if (!m_Program.initialized) {
        return false;
    }
    const INPUT_SAMPLE *const samples = input;
    if (samples[0].frame_microseconds < samples[0].origin_microseconds) {
        LOG_ERROR("TH03 audio clock precedes its origin");
        return false;
    }
    const uint64_t elapsed =
        samples[0].frame_microseconds - samples[0].origin_microseconds;
    const bool first_tick = !m_Program.started;
    if (first_tick) {
        Session_Announce();
        Audio_InitMusic(
            m_Program.pmd, m_Program.audio, &m_Assets.music,
            g_Session->options.music != 0);
        if (g_Session->options.music == 2) {
            Audio_InitMidi(&m_MidiSettings, Host_GetFiles());
        }
    }
    if (!Result_Log(Audio_Advance(elapsed * 1000), LOG_LEVEL_ERROR)) {
        return false;
    }
    if (first_tick) {
        m_Program.started = true;
        if (!M_Start()) {
            return false;
        }
    }
    if (Wait_HostTick()) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
        Wait_VSync();
        Text_AdvanceBlink();
    }
    const bool running = Scene_Update();
    Settings_Set(&g_Session->options);
    const PRESENT_SCANOUT text = g_Text->visible ? Text_Scanout : nullptr;
    Present_Draw(Video_Scanout, text);
    if (!Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR)) {
        return false;
    }
    return running;
}

static void M_Shutdown(void)
{
    Scene_Shutdown();
    Audio_InitMidi(nullptr, nullptr);
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    Audio_InitEffects(nullptr);
    PmdOutput_Close(m_Program.audio);
    Present_Shutdown();
    FontAssets_Free(&m_Assets.font);
    Arena_Free(&m_Arena);
    Text_ShutdownRam();
    Video_Shutdown();
    memset(&m_Program, 0, sizeof(m_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    Wait_BeginApplication();
    Input_Clear();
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
    .id = "th03",
    .title = "東方夢時空 ~ Phantasmagoria of Dim.Dream",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .load_settings = M_LoadSettings,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
