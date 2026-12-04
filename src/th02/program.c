#include "th02/program.h"

#include "th02/assets/data.h"
#include "th02/assets/fonts.h"
#include "th02/assets/saves.h"
#include "th02/assets/sprites.h"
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
#include "th02/scenes/bonus.h"
#include "th02/scenes/ending.h"
#include "th02/scenes/game_over.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/options.h"
#include "th02/scenes/pause.h"
#include "th02/scenes/scores.h"
#include "th02/scenes/select.h"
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
static const char *const m_SceneNames[] = {
    "",        "gameplay",   "Extra",        "high scores",
    "options", "music room", "demo playback"
};

static RESULT M_LoadAssets(VFS *const files)
{
    MUST(Data_LoadDemos(files, g_Program.assets.demos));
    RESULT result = Title_Load(
        files, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.title);
    if (IS_OK(result)) {
        result = Scores_Load(
            files, Arena_Allocator(&g_Program.assets.arena),
            &g_Program.assets.scores);
    }
    if (IS_OK(result)) {
        const FONTS_GLYPH_LOADER font =
            Fonts_GetGlyphLoader(&g_Program.display.font);
        result = Options_Load(
            &font, Arena_Allocator(&g_Program.assets.arena),
            &g_Program.assets.options);
        if (IS_OK(result)) {
            result = MusicRoom_Load(
                files, &font, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.music_room);
        }
        if (IS_OK(result)) {
            result = Select_Load(
                files, &font, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.select);
        }
    }
    if (IS_OK(result)) {
        result = Sprites_LoadGameplay(
            files, Arena_Allocator(&g_Program.assets.arena),
            &g_Program.assets.gameplay);
    }
    if (IS_OK(result)) {
        for (uint8_t shot = 0; IS_OK(result) && shot < SHOT_TYPE_COUNT;
             shot++) {
            result = Sprites_LoadBomb(
                files, shot, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.bombs[shot]);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMarisa(
                files, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.gameplay.bosses.marisa);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMima(
                files, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.gameplay.bosses.mima);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadSigma(
                files, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.gameplay.bosses.sigma);
        }
        for (uint8_t stage = 0; IS_OK(result) && stage < STAGE_COUNT; stage++) {
            g_Program.assets.stage_patterns[stage] =
                g_Program.assets.gameplay.patterns;
            result = Sprites_LoadStage(
                files, stage, Arena_Allocator(&g_Program.assets.arena),
                &g_Program.assets.stage_patterns[stage],
                &g_Program.assets.stages[stage]);
            if (IS_OK(result)) {
                result = Scripts_LoadDialogue(
                    files, stage, Arena_Allocator(&g_Program.assets.arena),
                    &g_Program.assets.gameplay.bosses.stages[stage]);
            }
        }
    }
    if (IS_OK(result)) {
        const FONTS_GLYPH_LOADER font =
            Fonts_GetGlyphLoader(&g_Program.display.font);
        result = Ending_Load(
            files, &font, Arena_Allocator(&g_Program.assets.arena),
            &g_Program.assets.ending);
    }
    if (IS_OK(result)) {
        result = Data_LoadMusic(
            files, Arena_Allocator(&g_Program.assets.arena),
            &g_Program.assets.music);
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
        m_Program.live_clocks[0] =
            (INPUT_TIME_SAMPLE) { .key = INPUT_TIME_FRAME,
                                  .microseconds = Shell_GetWallClock() * 1000 };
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
    g_Program.run.request = TITLE_MENU_NONE;
    g_Program.run.game_over = g_Program.run.ending_program = false;
    g_Program.run.save_scores = g_Program.run.save_settings = m_Program.failed =
        false;
    Bonus_Init();
    m_Program.audio.pmd = nullptr;
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    m_Program.audio.output = nullptr;
    Audio_InitEffects(nullptr);
    Wait_BeginApplication(&m_Program.clock);
    Arena_Init(&g_Program.assets.arena, "TH02 assets", 32 * 1024 * 1024);
    VFS *const files = Shell_GetFiles();
    MUST(Data_MountArchive(files));
    MUST(Saves_LoadScores(files, Shell_GetUserFiles(), &g_Program.run.scores));
    Result_Log(
        Saves_ImportSettings(files, Shell_GetUserFiles(), &g_Settings),
        LOG_LEVEL_WARNING);
    MUST(Fonts_Load(&g_Program.display.font));
    MUST(M_LoadAssets(files));
    PMD_EFFECTS *effect_bank;
    MUST(Data_LoadEffects(
        files, Arena_Allocator(&g_Program.assets.arena), &effect_bank));
    MUST(Pmd_Init(
        effect_bank, PMD_BOARD_86, 0, Arena_Allocator(&g_Program.assets.arena),
        &m_Program.audio.pmd));
    m_Program.host_origin = Shell_GetWallClock() * 1000;
    Audio_InitEffects(m_Program.audio.pmd);
    if (Audio_IsInitialized()) {
        Result_Log(
            PmdOutput_Create(
                Arena_Allocator(&g_Program.assets.arena),
                &m_Program.audio.output),
            LOG_LEVEL_WARNING);
    }
    Audio_InitMusic(
        m_Program.audio.pmd, m_Program.audio.output, &g_Program.assets.music,
        g_Settings.music != SETTINGS_MUSIC_OFF);
    g_Program.display.saved_gaiji = g_Program.display.gaiji;
    g_Program.display.gaiji = g_Program.assets.title.gaiji;
    g_Program.display.font_saved = true;
    g_Program.assets.title.menu.glyphs = &g_Program.display.gaiji;
    Video_Init(Arena_Allocator(&g_Program.assets.arena));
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
    Options_Init();
    MusicRoom_Init();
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
    const bool title = Scene_Get() == SCENE_TITLE;
    Input_Latch(raw);
    if (!Scene_Update()) {
        return false;
    }
    // The launcher hides text while its logo runs.
    const bool text_visible = text_shown
        && !(title && Scene_Get() == SCENE_TITLE && Title_GetSample().logo);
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
    if (g_Program.run.request != TITLE_MENU_NONE) {
        LOG_ERROR(
            "cannot open %s: its assets are not loaded",
            m_SceneNames[g_Program.run.request]);
        g_Program.run.request = TITLE_MENU_NONE;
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
    Arena_Free(&g_Program.assets.arena);
    GameManager_End();
    Pause_Init();
    Title_Init();
    Bonus_Init();
    Ending_Init();
    GameOver_Init();
    g_Program.run.save_scores = g_Program.run.save_settings = false;
    memset(&g_Program.assets.gameplay, 0, sizeof(g_Program.assets.gameplay));
    memset(g_Program.assets.demos, 0, sizeof(g_Program.assets.demos));
    memset(&g_Program.assets.music, 0, sizeof(g_Program.assets.music));
    memset(
        g_Program.assets.stage_patterns, 0,
        sizeof(g_Program.assets.stage_patterns));
    memset(g_Program.assets.stages, 0, sizeof(g_Program.assets.stages));
    memset(g_Program.assets.bombs, 0, sizeof(g_Program.assets.bombs));
    memset(g_Program.assets.bomb_tail, 0, sizeof(g_Program.assets.bomb_tail));
    memset(g_Program.assets.bomb_slack, 0, sizeof(g_Program.assets.bomb_slack));
    memset(&g_Program.assets.ending, 0, sizeof(g_Program.assets.ending));
    memset(&g_Program.assets.options, 0, sizeof(g_Program.assets.options));
    memset(&g_Program.assets.select, 0, sizeof(g_Program.assets.select));
    memset(&g_Program.assets.scores, 0, sizeof(g_Program.assets.scores));
    memset(
        &g_Program.assets.music_room, 0, sizeof(g_Program.assets.music_room));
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
    .settings_schema = &g_SettingsSchema,
    .settings = &g_Settings,
    .data_files = m_DataFiles,
    .data_file_count = ARRAY_SIZE(m_DataFiles),
    .init = M_Init,
    .tick = M_Tick,
    .shutdown = M_Shutdown,
};
