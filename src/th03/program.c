#include "th03/program.h"

#include "th03/assets/loaders/cutscene.h"
#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/gameplay.h"
#include "th03/assets/loaders/logo.h"
#include "th03/assets/loaders/saves.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/high_scores.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/scenes/title.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "pc98/pmd/output.h"
#include "pc98/present.h"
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
static TEXT_FONT m_Font;
static PROGRAM_ASSETS m_Assets;
static bool m_SkipLogo;

const PROGRAM_KIND *const g_ProgramKind = &m_Program.program;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static RESULT M_ImportSettings(void)
{
    SETTINGS settings = *g_Settings;
    MUST(Saves_ImportSettings(
        Shell_GetFiles(), Shell_GetUserFiles(), &settings));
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
    MUST(Data_MountArchives(Shell_GetFiles()));
    Result_Log(M_ImportSettings(), LOG_LEVEL_WARNING);
    Session_Init(g_Settings);
    Arena_Init(&m_Arena, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.music));
    MUST(Pmd_Init(
        m_Assets.music.effects, PMD_BOARD_86, 0, Arena_Allocator(&m_Arena),
        &m_Program.pmd));
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Open(Arena_Allocator(&m_Arena), &m_Program.audio),
            LOG_LEVEL_WARNING);
    }
    Audio_InitEffects(m_Program.pmd);
    MUST(Fonts_Load(&m_Font));
    MUST(LogoAssets_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.logo));
    MUST(TitleAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena), &m_Assets.title));
    MUST(SelectAssets_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.select));
    MUST(StageIntroAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.stage_intro));
    MUST(GameplayAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.battle));
    MUST(HighScoresAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.scores));
    MUST(WinnerAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.winner));
    MUST(GameOverAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.game_over));
    MUST(CutsceneAssets_Load(
        Shell_GetFiles(), &m_Font, m_Assets.title.gaiji,
        Arena_Allocator(&m_Arena), &m_Assets.cutscenes));
    MUST(EndingAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.ending));
    MUST(MusicRoomAssets_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.music_room));
    Video_Init(Arena_Allocator(&m_Arena));
    Palette_Init(Video_SetDac);
    Random_Init(RANDOM_RING_END_ZERO);
    Menu_Init(&g_TitleMenu);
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

void Program_SkipLogo(void)
{
    m_SkipLogo = true;
}

// Starts the original program the current scene runs in when it differs
// from from's: resets the clock and the kept input.
static void M_Enter(const SCENE from)
{
    const PROGRAM_KIND program = M_Kind(g_SceneStack->scenes[0]);
    if (program != M_Kind(from)) {
        Wait_BeginProgram();
        Input_Clear();
    }
    m_Program.program = program;
}

// OP.EXE runs its first screen in the tick it starts, so the opening hands
// over before the tick's own scene update.
static bool M_Start(void)
{
    const SCENE first = m_SkipLogo ? SCENE_OPENING : SCENE_LOGO;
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
            g_Session->options.music == 1);
        if (g_Session->options.music == 2) {
            LOG_WARNING("TH03 MIDI playback is unavailable");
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
    Present_Draw(Video_Scanout, g_Video->palette, text);
    if (!Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR)) {
        return false;
    }
    return running;
}

static void M_Shutdown(void)
{
    Gameplay_End();
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    Audio_InitEffects(nullptr);
    PmdOutput_Close(m_Program.audio);
    Present_Shutdown();
    Fonts_Free(&m_Font);
    Arena_Free(&m_Arena);
    Text_ShutdownRam();
    Video_Shutdown();
    memset(&m_Program, 0, sizeof(m_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    Wait_BeginApplication();
    Input_Clear();
}

const GAME_DESC g_GameDesc = {
    .id = "th03",
    .title = "東方夢時空 ~ Phantasmagoria of Dim.Dream",
    .version = GAME_VERSION,
    .logical_width = 640,
    .logical_height = 400,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
