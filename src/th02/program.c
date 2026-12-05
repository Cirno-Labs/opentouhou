#include "th02/program.h"

#include "th02/assets/loaders/data.h"
#include "th02/assets/loaders/fonts.h"
#include "th02/assets/loaders/saves.h"
#include "th02/assets/loaders/sprites.h"
#include "th02/assets/state.h"
#include "th02/audio.h"
#include "th02/bomb.h"
#include "th02/bosses/boss.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/present.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/effects.h"
#include "th02/game_manager.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/items.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/scenes/logo.h"
#include "th02/scenes/options.h"
#include "th02/scenes/title.h"
#include "th02/score.h"
#include "th02/session.h"
#include "th02/stage.h"
#include "th02/version.h"
#include "th02/wait.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/vfs.h"
#include "pc98/pmd.h"
#include "pc98/pmd_data.h"
#include "shell/game.h"

#include <string.h>
#include <time.h>

typedef struct {
    PMD *pmd;
    PMD_OUTPUT *output;
} PROGRAM_AUDIO;

typedef struct {
    PROGRAM_AUDIO audio;
    bool failed;
    VSYNC_CLOCK clock;
    bool initialized;
    bool live_clock_enabled;
    INPUT_TIME_SAMPLE live_clocks[3];
    uint64_t host_origin;
} PROGRAM;

static const char *const m_DataFiles[] = { "TOUHOU.DAT", DATA_ARCHIVE };

PROGRAM_SHARED g_Program;

static PROGRAM m_Program;
static ARENA m_Arena;
static PROGRAM_ASSETS m_Assets;

const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static RESULT M_LoadSceneAssets(VFS *const files)
{
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Arena);
    const FONTS_GLYPH_LOADER font =
        Fonts_GetGlyphLoader(&g_Program.display.font);
    MUST(Sprites_LoadLogo(files, allocator, &m_Assets.logo));
    MUST(Title_LoadAssets(files, allocator, &m_Assets.title));
    MUST(Options_LoadAssets(&font, allocator, &m_Assets.options));
    MUST(MusicRoom_LoadAssets(files, &font, allocator, &m_Assets.music_room));
    MUST(Select_LoadAssets(files, &font, allocator, &m_Assets.select));
    MUST(Scores_LoadAssets(files, allocator, &m_Assets.scores));
    return Ending_LoadAssets(files, &font, allocator, &m_Assets.ending);
}

static RESULT M_LoadAssets(VFS *const files)
{
    MUST(M_LoadSceneAssets(files));
    MUST(Data_LoadDemos(files, m_Assets.demos));
    RESULT result = Sprites_LoadGameplay(
        files, Arena_Allocator(&m_Arena), &m_Assets.gameplay);
    if (IS_OK(result)) {
        for (uint8_t shot = 0; IS_OK(result) && shot < SHOT_TYPE_COUNT;
             shot++) {
            result = Sprites_LoadBomb(
                files, shot, Arena_Allocator(&m_Arena), &m_Assets.bombs[shot]);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMarisa(
                files, Arena_Allocator(&m_Arena),
                &m_Assets.gameplay.bosses.marisa);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMima(
                files, Arena_Allocator(&m_Arena),
                &m_Assets.gameplay.bosses.mima);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadSigma(
                files, Arena_Allocator(&m_Arena),
                &m_Assets.gameplay.bosses.sigma);
        }
        for (uint8_t stage = 0; IS_OK(result) && stage < STAGE_COUNT; stage++) {
            m_Assets.stage_patterns[stage] = m_Assets.gameplay.patterns;
            result = Sprites_LoadStage(
                files, stage, Arena_Allocator(&m_Arena),
                &m_Assets.stage_patterns[stage], &m_Assets.stages[stage]);
            if (IS_OK(result)) {
                result = Scripts_LoadDialogue(
                    files, stage, Arena_Allocator(&m_Arena),
                    &m_Assets.gameplay.bosses.stages[stage]);
            }
        }
    }
    if (IS_OK(result)) {
        result =
            Data_LoadMusic(files, Arena_Allocator(&m_Arena), &m_Assets.music);
    }
    return result;
}

// Fills in the live wall clock and the local date when the input has
// none. Only the real program enables this, so tests, replays and
// captures keep AudioClock inactive and the date unspecified.
static void M_PrepareInput(void *const input)
{
    if (!m_Program.live_clock_enabled) {
        return;
    }
    INPUT_SAMPLE *const raw = input;
    if (raw->clock_count == 0) {
        m_Program.live_clocks[0] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_FRAME,
            .microseconds = Shell_GetWallClock() * 1000,
        };
        m_Program.live_clocks[1] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_ORIGIN,
            .microseconds = m_Program.host_origin,
        };
        m_Program.live_clocks[2] = (INPUT_TIME_SAMPLE) {
            .key = INPUT_TIME_SCANOUT_KEY,
            .microseconds = m_Program.live_clocks[0].microseconds,
        };
        raw->clocks = m_Program.live_clocks;
        raw->clock_count = ARRAY_SIZE(m_Program.live_clocks);
    }
    if (raw->date == 0) {
        raw->date = 19000101;
        const time_t now = time(nullptr);
        const struct tm *const local = localtime(&now);
        if (local != nullptr) {
            raw->date = (uint32_t)(local->tm_year + 1900) * 10000
                + (uint32_t)(local->tm_mon + 1) * 100
                + (uint32_t)local->tm_mday;
        }
    }
}

static RESULT M_Init(void)
{
    g_Program.display.font_saved = false;
    m_Program.initialized = false;
    g_Program.run.game_over = g_Program.run.ending_program = false;
    g_Program.run.save_scores = g_Program.run.save_settings = m_Program.failed =
        false;
    m_Program.audio.pmd = nullptr;
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    m_Program.audio.output = nullptr;
    Audio_InitEffects(nullptr);
    Wait_BeginApplication(&m_Program.clock);
    Arena_Init(&m_Arena, "TH02 assets", 32 * 1024 * 1024);
    VFS *const files = Shell_GetFiles();
    MUST(Data_MountArchive(files));
    MUST(Saves_LoadScores(files, Shell_GetUserFiles(), &g_Program.run.scores));
    Result_Log(
        Saves_ImportSettings(files, Shell_GetUserFiles(), &g_Settings),
        LOG_LEVEL_WARNING);
    MUST(Fonts_Load(&g_Program.display.font));
    MUST(M_LoadAssets(files));
    const FONTS_TRAM_LOADER tram_font =
        Fonts_GetTramLoader(&g_Program.display.font);
    GameManager_Init(&tram_font);
    PMD_EFFECTS *effect_bank;
    MUST(Data_LoadEffects(files, Arena_Allocator(&m_Arena), &effect_bank));
    MUST(Pmd_Init(
        effect_bank, PMD_BOARD_86, 0, Arena_Allocator(&m_Arena),
        &m_Program.audio.pmd));
    m_Program.host_origin = Shell_GetWallClock() * 1000;
    Audio_InitEffects(m_Program.audio.pmd);
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Create(
                Arena_Allocator(&m_Arena), &m_Program.audio.output),
            LOG_LEVEL_WARNING);
    }
    Audio_InitMusic(
        m_Program.audio.pmd, m_Program.audio.output, &m_Assets.music,
        g_Settings.music != SETTINGS_MUSIC_OFF);
    g_Program.display.saved_gaiji = g_Program.display.gaiji;
    g_Program.display.font_saved = true;
    Video_Init(Arena_Allocator(&m_Arena));
    Text_InitRam();
    Text_DisplayInit(&g_Program.display.text, 0);
    Text_ConsoleInit(
        &g_Program.display.console, TRAM_CONSOLE_DEFAULT_ATTRIBUTE);
    g_Program.display.console.cursor_visible = false;
    g_Program.display.console.system_line_visible = false;
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();

    Session_Init(&g_Program.run.session);
    g_Program.run.session.reduce_effects = g_Settings.reduce_effects;
    MUST(Scene_Init(&g_SceneFlow));
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

static bool M_Update(const void *const input)
{
    const INPUT_SAMPLE *const raw = input;
    const bool edge = VSync_Advance(&m_Program.clock);
    if (edge) {
        Text_AdvanceBlink(&g_Program.display.text);
        Hook_Call(PROGRAM_EVENT_VSYNC, nullptr);
        Wait_VSync();
    }
    for (size_t i = 0; i < raw->clock_count; i++) {
        if (raw->clocks[i].key == INPUT_TIME_SCANOUT_KEY) {
            Text_SampleClock(
                &g_Program.display.text, raw->clocks[i].microseconds);
            break;
        }
    }
    const bool text_shown = g_Program.display.text.visible;
    Input_Latch(raw);
    if (!Scene_Update()) {
        return false;
    }
    // The launcher hides text while its logo runs.
    const bool text_visible = text_shown && Scene_Get() != SCENE_LOGO;
    Audio_End();
    if (Audio_Failed()) {
        return false;
    }
    const FONTS_TRAM_LOADER font = Fonts_GetTramLoader(&g_Program.display.font);
    Present_Draw(
        text_visible, &g_Program.display.gaiji, &font,
        g_Program.display.text.first_cell,
        Text_IsBlinkVisible(&g_Program.display.text));
    return true;
}

static bool M_FinishTick(void)
{
    if (!m_Program.initialized) {
        return true;
    }
    bool success = true;
    if (g_Program.run.save_scores) {
        g_Program.run.save_scores = false;
        success = Result_Log(
            Saves_SaveScores(Shell_GetUserFiles(), &g_Program.run.scores),
            LOG_LEVEL_ERROR);
    }
    if (g_Program.run.save_settings) {
        g_Program.run.save_settings = false;
        Shell_RequestSaveSettings();
    }
    if (Audio_Failed()) {
        const RESULT error = Audio_TakeError();
        Result_Log(error, LOG_LEVEL_ERROR);
        success = false;
    }
    m_Program.failed |= !success;
    return success;
}

static bool M_Tick(const void *const input)
{
    if (m_Program.failed) {
        return false;
    }
    INPUT_SAMPLE raw = *(const INPUT_SAMPLE *)input;
    M_PrepareInput(&raw);
    Audio_Begin(raw.clocks, raw.clock_count);
    const bool running = !Audio_Failed() && M_Update(&raw);
    const bool success = M_FinishTick();
    return running && success;
}

static void M_Shutdown(void)
{
    M_FinishTick();
    m_Program.initialized = false;
    if (g_Program.display.font_saved) {
        g_Program.display.gaiji = g_Program.display.saved_gaiji;
        g_Program.display.font_saved = false;
    }
    Present_Shutdown();
    Fonts_Free(&g_Program.display.font);
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    PmdOutput_Free(m_Program.audio.output);
    m_Program.audio.output = nullptr;
    if (m_Program.audio.pmd != nullptr) {
        Pmd_Stop(m_Program.audio.pmd);
    }
    Audio_InitEffects(nullptr);
    m_Program.audio.pmd = nullptr;
    Arena_Free(&m_Arena);
    GameManager_End();
    g_Program.run.save_scores = g_Program.run.save_settings = false;
    memset(&m_Assets, 0, sizeof(m_Assets));
}

void Program_EnableLiveClock(void)
{
    m_Program.live_clock_enabled = true;
}

bool Program_Failed(void)
{
    return m_Program.failed;
}

void Program_GetView(PROGRAM_VIEW *const out)
{
    *out = (PROGRAM_VIEW) {
        .scene = Scene_Get(),
        .playing = Scene_Get() == SCENE_GAMEPLAY && !g_Program.run.game_over,
        .frame = g_Program.run.session.frame,
        .stage = g_Program.run.session.stage,
        .reduce_effects = g_Program.run.session.reduce_effects,
        .ending_program = g_Program.run.ending_program,
        .logo_frame = Logo_GetFrame(),
        .title = Title_GetSample(),
        .options = Options_GetSample(),
        .boss_damage = Boss_GetDamage(),
    };
}

const GAME_DESC g_GameDesc = {
    .id = "th02",
    .title = "東方封魔録 ~ the Story of Eastern Wonderland",
    .version = GAME_VERSION,
    .logical_width = VIDEO_WIDTH,
    .logical_height = VIDEO_HEIGHT,
    .input_schema = &g_InputSchema,
    .load_settings = Settings_Load,
    .save_settings = Settings_Save,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
