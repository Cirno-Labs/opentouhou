#include "th03/program.h"

#include "th03/assets/loaders/data.h"
#include "th03/assets/loaders/fonts.h"
#include "th03/assets/loaders/saves.h"
#include "th03/assets/state.h"
#include "th03/audio.h"
#include "th03/cutscene.h"
#include "th03/display/palette.h"
#include "th03/display/present.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/input.h"
#include "th03/scene.h"
#include "th03/version.h"
#include "th03/wait.h"

#include "core/audio/device.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "pc98/pmd/output.h"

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
};

PROGRAM_SHARED g_Program;

static PROGRAM m_Program;
static ARENA m_Arena;
static TEXT_FONT m_Font;
static PROGRAM_ASSETS m_Assets;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static RESULT M_Init(void)
{
    memset(&m_Program, 0, sizeof(m_Program));
    memset(&g_Program, 0, sizeof(g_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    Input_Reset();
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    FAIL_IF(
        g_Settings.rank < DIFFICULTY_EASY
            || g_Settings.rank > DIFFICULTY_LUNATIC || g_Settings.music < 0
            || g_Settings.music > 2 || g_Settings.keys < 0
            || g_Settings.keys > 2,
        "Invalid TH03 settings");
    MUST(Data_MountArchives(Shell_GetFiles()));
    Result_Log(
        Saves_ImportSettings(
            Shell_GetFiles(), Shell_GetUserFiles(), &g_Settings),
        LOG_LEVEL_WARNING);
    Session_Init(&g_Program.run.session, &g_Settings);
    MUST(Saves_LoadScores(
        Shell_GetFiles(), Shell_GetUserFiles(), &g_Program.run.scores));
    g_Program.run.session.characters_unlocked =
        Saves_CharactersUnlocked(&g_Program.run.scores);
    Arena_Init(&m_Arena, "TH03 assets", 32 * 1024 * 1024);
    MUST(Data_LoadMusic(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.music));
    MUST(Pmd_Init(
        m_Assets.music.effects, PMD_BOARD_86, 0, Arena_Allocator(&m_Arena),
        &m_Program.pmd));
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Create(Arena_Allocator(&m_Arena), &m_Program.audio),
            LOG_LEVEL_WARNING);
    }
    Audio_InitEffects(m_Program.pmd);
    MUST(Fonts_Load(&m_Font));
    MUST(Title_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena), &m_Assets.title));
    MUST(Selection_Load(
        Shell_GetFiles(), Arena_Allocator(&m_Arena), &m_Assets.selection));
    MUST(StageIntro_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.stage_intro));
    MUST(Gameplay_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.battle));
    MUST(Scores_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.scores));
    MUST(Winner_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.winner));
    MUST(GameOver_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.game_over));
    MUST(Cutscene_Load(
        Shell_GetFiles(), &m_Font, m_Assets.title.gaiji,
        Arena_Allocator(&m_Arena), &m_Assets.cutscenes));
    MUST(Ending_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.ending));
    MUST(MusicRoom_Load(
        Shell_GetFiles(), &m_Font, Arena_Allocator(&m_Arena),
        &m_Assets.music_room));
    Video_Init(Arena_Allocator(&m_Arena));
    Palette_Init();
    Palette_Show();
    Text_InitRam();
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

static PROGRAM_KIND M_Kind(const SCENE scene)
{
    if (scene == SCENE_NONE) {
        return PROGRAM_STARTUP;
    }
    switch (scene) {
    case SCENE_OPENING:
    case SCENE_TITLE:
    case SCENE_SELECTION:
    case SCENE_MUSIC_ROOM:
        return PROGRAM_OPENING;
    case SCENE_BATTLE:
    case SCENE_PAUSE:
        return PROGRAM_MAIN;
    default:
        return PROGRAM_MAINL;
    }
}

void Program_Enter(const SCENE from)
{
    const PROGRAM_KIND program = M_Kind(Scene_Get());
    if (program != M_Kind(from)) {
        Wait_BeginProgram(&g_Program.run.clock);
        Input_Reset();
    }
    m_Program.program = program;
}

// OP.EXE runs its first screen in the tick it starts, so the opening hands
// over before the tick's own scene update.
static bool M_Start(void)
{
    return Result_Log(Scene_Init(&g_SceneFlow), LOG_LEVEL_ERROR)
        && Scene_Update();
}

static bool M_Tick(const void *const input)
{
    Input_Sense(input);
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
    SESSION *const session = &g_Program.run.session;
    const bool first_tick = !m_Program.started;
    if (first_tick) {
        Hook_Call(PROGRAM_EVENT_START, session);
        Audio_InitMusic(
            m_Program.pmd, m_Program.audio, &m_Assets.music,
            session->options.music == 1);
        if (session->options.music == 2) {
            LOG_WARNING("TH03 MIDI playback is unavailable");
        }
    }
    if (!Result_Log(Audio_Advance(elapsed), LOG_LEVEL_ERROR)) {
        return false;
    }
    if (first_tick) {
        m_Program.started = true;
        if (!M_Start()) {
            return false;
        }
    }
    if (Wait_HostTick(&g_Program.run.clock)) {
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
        Wait_VSync(&g_Program.run.clock);
        Text_AdvanceBlink();
    }
    const bool running = Scene_Update();
    g_Settings = session->options;
    Present_Draw();
    if (g_Program.run.save_scores) {
        g_Program.run.save_scores = false;
        if (!Result_Log(
                Saves_SaveScores(Shell_GetUserFiles(), &g_Program.run.scores),
                LOG_LEVEL_ERROR)) {
            return false;
        }
    }
    return running;
}

static void M_Shutdown(void)
{
    Gameplay_End();
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    Audio_InitEffects(nullptr);
    PmdOutput_Free(m_Program.audio);
    Present_Shutdown();
    Fonts_Free(&m_Font);
    Arena_Free(&m_Arena);
    memset(&m_Program, 0, sizeof(m_Program));
    memset(&g_Program, 0, sizeof(g_Program));
    memset(&m_Assets, 0, sizeof(m_Assets));
    Input_Reset();
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = (PROGRAM_VIEW) {
        .program = m_Program.program,
        .input = Input_GetKept(),
        .options = g_Program.run.session.options,
        .seed = g_Program.run.session.seed,
        .mode = g_Program.run.session.mode,
        .paletted = {
            g_Program.run.session.paletted[0],
            g_Program.run.session.paletted[1],
        },
        .stage = g_Program.run.session.stage,
        .lives = g_Program.run.session.lives,
        .credits = g_Program.run.session.credits,
        .winner = g_Program.run.session.winner,
        .count1 = g_Program.run.clock.count1,
        .count2 = g_Program.run.clock.count2,
    };
    if (m_Program.started && Scene_Get() == SCENE_BATTLE) {
        Gameplay_GetView(&out->battle);
    }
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
