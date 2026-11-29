#include "th02/program.h"

#include "th02/assets/archive.h"
#include "th02/assets/demos.h"
#include "th02/assets/fonts.h"
#include "th02/assets/music.h"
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
#include "th02/gameplay.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/items.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/score.h"
#include "th02/screens/bonus.h"
#include "th02/screens/ending.h"
#include "th02/screens/game_over.h"
#include "th02/screens/opening.h"
#include "th02/screens/options.h"
#include "th02/screens/scores.h"
#include "th02/session.h"
#include "th02/stage.h"
#include "th02/version.h"
#include "th02/wait.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "core/vfs.h"
#include "pc98/pmd.h"
#include "pc98/pmd_data.h"
#include "shell/game.h"

#include <string.h>
#include <time.h>

// Everything the program loads, in one arena.
typedef struct {
    ARENA arena;
    OPENING_ASSETS opening;
    GAMEPLAY_ASSETS gameplay;
    MUSIC_ASSETS music;
    ENDING_ASSETS ending;
    PATTERN_BANK stage_patterns[6];
    STAGE_ASSETS stages[6];
    BOMB_ASSETS bombs[3];
    uint8_t bomb_tail[BOMB_TAIL_SIZE];
    uint8_t bomb_slack[BOMB_TAIL_SLACK];
    DEMO_RECORD demos[3];
} PROGRAM_ASSETS;

// The music driver, its clock and the sound options.
typedef struct {
    PMD *pmd;
    MUSIC_FADE music_fade;
    bool music_loaded;
    GAME_AUDIO *game;
    OPTIONS_MENU_SOUND sound;
} PROGRAM_AUDIO;

// Text RAM, the gaiji in use and the font.
typedef struct {
    TRAM_DISPLAY text;
    TRAM_CONSOLE console;
    GAIJI gaiji;
    GAIJI saved_gaiji;
    bool font_saved;
    TEXT_FONT font;
} PROGRAM_DISPLAY;

// The current scene and the run it plays, with the pending saves.
typedef struct {
    PROGRAM_SCENE scene;
    MAIN_MENU_ACTION request;
    SESSION session;
    HIGH_SCORES scores;
    bool save_scores;
    bool save_settings;
    HUD_WIPE stage_leave;
} PROGRAM_SCENES;

typedef struct {
    PROGRAM_ASSETS assets;
    PROGRAM_AUDIO audio;
    PROGRAM_DISPLAY display;
    PROGRAM_SCENES scenes;
    bool failed;
    VSYNC_CLOCK clock;
    bool initialized;
    bool live_clock_enabled;
    INPUT_TIME_SAMPLE live_clocks[3];
    uint64_t host_origin;
} PROGRAM;

static const char *const m_DataFiles[] = { "TOUHOU.DAT", "東方封魔.録" };

static PROGRAM m_Program;

PROGRAM_HOOKS g_ProgramHooks;

static void M_StopMusic(void)
{
    Audio_Advance(INPUT_TIME_STOP);
    Audio_MuteFade(&m_Program.audio.music_fade);
    Pmd_Stop(m_Program.audio.pmd);
}

static void M_LoadMusic(const MUSIC_ID song)
{
    if (!Audio_Failed()) {
        Audio_Advance(INPUT_TIME_LOAD);
        Audio_MuteFade(&m_Program.audio.music_fade);
        m_Program.audio.music_loaded = true;
        Pmd_Load(m_Program.audio.pmd, m_Program.assets.music.songs[song]);
    }
}

static void M_StartMusic(void)
{
    if (Audio_Failed()) {
        return;
    }
    if (m_Program.audio.sound.fm_possible && m_Program.audio.music_loaded) {
        Audio_Advance(INPUT_TIME_START);
        Audio_ClearFade(&m_Program.audio.music_fade);
        Pmd_Start(m_Program.audio.pmd);
    } else {
        M_StopMusic();
    }
}

static void M_TitleMusic(
    void *const context, const TITLE_AUDIO_REQUEST *const request)
{
    if (request->midi) {
        return;
    }
    if (request->action == TITLE_STOP_SONG) {
        if (m_Program.audio.sound.active) {
            M_StopMusic();
        }
    } else if (request->action == TITLE_LOAD_MENU_SONG) {
        M_LoadMusic(MUSIC_OP);
    } else if (request->action == TITLE_PLAY_SONG) {
        M_StartMusic();
    } else if (request->action == TITLE_FORCE_EFFECT) {
        Audio_ForceEffect(request->effect);
    }
}

static void M_RoomMusic(
    void *const context, const MUSIC_ROOM_AUDIO_REQUEST *const request)
{
    static const MUSIC_ID songs[MUSIC_ROOM_TRACK_COUNT] = {
        MUSIC_OP,     MUSIC_STAGE0, MUSIC_STAGE1, MUSIC_STAGE2, MUSIC_STAGE3,
        MUSIC_STAGE4, MUSIC_BOSS1,  MUSIC_BOSS4,  MUSIC_BOSS2,  MUSIC_BOSS3,
        MUSIC_MIMA,   MUSIC_END1,   MUSIC_ENDING, MUSIC_STAGE5, MUSIC_BOSS5,
    };
    if (request->midi || request->track >= MUSIC_ROOM_TRACK_COUNT) {
        return;
    }
    if (request->action == MUSIC_ROOM_LOAD) {
        M_LoadMusic(songs[request->track]);
    } else {
        M_StartMusic();
    }
}

static void M_OptionsMusic(
    void *const context, const OPTIONS_MENU_SOUND_EVENT *const event)
{
    if (event->action == OPTIONS_MENU_SOUND_STOP) {
        M_StopMusic();
    } else if (
        event->action == OPTIONS_MENU_SOUND_PLAY && !event->midi_active) {
        M_StartMusic();
    }
}

static void M_StoryAudio(void *const context, const STORY_MUSIC song)
{
    M_LoadMusic(song == STORY_MUSIC_INTRO ? MUSIC_END1 : MUSIC_ENDING);
    M_StartMusic();
}

static void M_StageMusic(void *const context)
{
    if (m_Program.audio.sound.active) {
        M_StopMusic();
    }
    M_LoadMusic((MUSIC_ID)(MUSIC_STAGE0 + m_Program.scenes.session.stage));
    M_StartMusic();
}

static void M_BossMusic(void *const context)
{
    static const MUSIC_ID songs[] = {
        MUSIC_BOSS1, MUSIC_BOSS4, MUSIC_BOSS2,
        MUSIC_BOSS3, MUSIC_MIMA,  MUSIC_BOSS5,
    };
    if (m_Program.audio.sound.active) {
        M_StopMusic();
    }
    M_LoadMusic(songs[m_Program.scenes.session.stage]);
    M_StartMusic();
}

static void M_FadeAudio(const uint8_t speed)
{
    if (m_Program.audio.sound.active) {
        Audio_FadeOut(&m_Program.audio.music_fade, speed);
        Pmd_Fade(m_Program.audio.pmd, (int8_t)speed);
    }
}

static void M_MimaMusic(void *const context, const BOSS_MUSIC_REQUEST request)
{
    if (request == BOSS_MUSIC_START) {
        M_BossMusic(context);
    } else if (request == BOSS_MUSIC_STOP) {
        M_StopMusic();
    } else {
        M_FadeAudio(10);
    }
}

static void M_SaveSettings(void *const context)
{
    m_Program.scenes.save_settings = true;
}

static void M_InitSound(OPTIONS_MENU_SOUND *const sound)
{
    memset(sound, 0, sizeof(*sound));
    sound->fm_available = true;
    sound->fm_possible = g_Settings.music != SETTINGS_MUSIC_OFF;
    sound->active = sound->fm_possible;
    sound->emit = M_OptionsMusic;
}

static OPENING_AUDIO M_OpeningAudio(void)
{
    return (OPENING_AUDIO) {
        .title = M_TitleMusic,
        .music = M_RoomMusic,
        .save_settings = M_SaveSettings,
    };
}

static GAMEPLAY_MUSIC M_GameplayAudio(const bool demo)
{
    return (GAMEPLAY_MUSIC) {
        .entry = demo ? nullptr : &m_Program.audio.music_fade,
        .stage = M_StageMusic,
        .bosses = { .boss = M_BossMusic, .transition = M_MimaMusic },
    };
}

static RESULT M_LoadAssets(VFS *const files)
{
    MUST(Demos_Load(files, m_Program.assets.demos));
    RESULT result = Opening_Load(
        files, &m_Program.display.font,
        Arena_Allocator(&m_Program.assets.arena), &m_Program.assets.opening);
    if (IS_OK(result)) {
        result = Sprites_LoadGameplay(
            files, Arena_Allocator(&m_Program.assets.arena),
            &m_Program.assets.gameplay);
    }
    if (IS_OK(result)) {
        for (uint8_t shot = 0; IS_OK(result) && shot < 3; shot++) {
            result = Sprites_LoadBomb(
                files, shot, Arena_Allocator(&m_Program.assets.arena),
                &m_Program.assets.bombs[shot]);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMarisa(
                files, Arena_Allocator(&m_Program.assets.arena),
                &m_Program.assets.gameplay.bosses.marisa);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadMima(
                files, Arena_Allocator(&m_Program.assets.arena),
                &m_Program.assets.gameplay.bosses.mima);
        }
        if (IS_OK(result)) {
            result = Sprites_LoadSigma(
                files, Arena_Allocator(&m_Program.assets.arena),
                &m_Program.assets.gameplay.bosses.sigma);
        }
        for (uint8_t stage = 0; IS_OK(result) && stage < 6; stage++) {
            m_Program.assets.stage_patterns[stage] =
                m_Program.assets.gameplay.patterns;
            result = Sprites_LoadStage(
                files, stage, Arena_Allocator(&m_Program.assets.arena),
                &m_Program.assets.stage_patterns[stage],
                &m_Program.assets.stages[stage]);
            if (IS_OK(result)) {
                result = Scripts_LoadDialogue(
                    files, stage, Arena_Allocator(&m_Program.assets.arena),
                    &m_Program.assets.gameplay.bosses.stages[stage]);
            }
        }
    }
    if (IS_OK(result)) {
        const DRAW_TEXT_FONT font = Fonts_Graphics(&m_Program.display.font);
        result = Ending_Load(
            files, &font, Arena_Allocator(&m_Program.assets.arena),
            &m_Program.assets.ending);
    }
    if (IS_OK(result)) {
        result = Music_Load(
            files, Arena_Allocator(&m_Program.assets.arena),
            &m_Program.assets.music);
    }
    return result;
}

// Fills in the live wall clock and local date for the real program, unless
// the caller already supplied clock samples or a date of its own.
// Program_EnableLiveClock gates this off everywhere else, so a test, a
// replay or a capture that leaves clock_count/date at zero keeps
// AudioClock inactive and the date unspecified, instead of racing the
// real clock.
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
    m_Program.display.font_saved = false;
    m_Program.initialized = false;
    m_Program.scenes.scene = PROGRAM_SCENE_OPENING;
    m_Program.scenes.request = MAIN_MENU_NONE;
    m_Program.scenes.save_scores = m_Program.scenes.save_settings =
        m_Program.failed = false;
    Bonus_Init();
    m_Program.audio.pmd = nullptr;
    Audio_InitFade(&m_Program.audio.music_fade);
    m_Program.audio.music_loaded = false;
    Audio_InitClock(nullptr, nullptr, nullptr);
    m_Program.audio.game = nullptr;
    Audio_InitEffects(nullptr);
    Wait_BeginApplication(&m_Program.clock);
    Arena_Init(&m_Program.assets.arena, "TH02 assets", 32 * 1024 * 1024);
    VFS *const files = Shell_GetFiles();
    MUST(Archive_Mount(files));
    MUST(Saves_LoadScores(
        files, Shell_GetUserFiles(), &m_Program.scenes.scores));
    Result_Log(
        Saves_ImportSettings(files, Shell_GetUserFiles(), &g_Settings),
        LOG_LEVEL_WARNING);
    MUST(Fonts_Open(&m_Program.display.font));
    MUST(M_LoadAssets(files));
    PMD_EFFECTS *effect_bank;
    MUST(Music_LoadEffects(
        files, Arena_Allocator(&m_Program.assets.arena), &effect_bank));
    MUST(Pmd_Init(
        effect_bank, PMD_BOARD_86, 0, Arena_Allocator(&m_Program.assets.arena),
        &m_Program.audio.pmd));
    m_Program.host_origin = Shell_GetWallClock() * 1000;
    Audio_InitEffects(m_Program.audio.pmd);
    if (Audio_IsInitialized()) {
        Result_Log(
            Audio_Prepare(
                Arena_Allocator(&m_Program.assets.arena),
                &m_Program.audio.game),
            LOG_LEVEL_WARNING);
    }
    Audio_InitClock(
        m_Program.audio.pmd, m_Program.audio.game, &m_Program.audio.music_fade);
    M_InitSound(&m_Program.audio.sound);
    m_Program.display.saved_gaiji = m_Program.display.gaiji;
    m_Program.display.gaiji = m_Program.assets.opening.gaiji;
    m_Program.display.font_saved = true;
    m_Program.assets.opening.title.glyphs = &m_Program.display.gaiji;
    Video_Init(Arena_Allocator(&m_Program.assets.arena));
    Text_InitRam();
    Text_DisplayInit(&m_Program.display.text, 0);
    Text_ConsoleInit(
        &m_Program.display.console, TRAM_CONSOLE_DEFAULT_ATTRIBUTE);
    m_Program.display.console.cursor_visible = false;
    m_Program.display.console.system_line_visible = false;
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();

    Session_Init(&m_Program.scenes.session);
    m_Program.scenes.session.reduce_effects = g_Settings.reduce_effects;
    const OPENING_AUDIO opening_audio = M_OpeningAudio();
    Opening_Begin(
        &m_Program.assets.opening, &m_Program.scenes.session, &g_Settings,
        &m_Program.scenes.scores, &m_Program.audio.sound,
        &m_Program.display.console, &opening_audio, 1);
    MUST(Present_Init());
    m_Program.initialized = true;
    return OK;
}

static void M_Opening(const INPUT_SAMPLE *const input)
{
    Palette_SetTone(0);
    Text_ConsoleClear(&m_Program.display.console);
    Draw_ClipReset();
    m_Program.display.gaiji = m_Program.assets.opening.gaiji;
    m_Program.scenes.scene = PROGRAM_SCENE_OPENING;
    if (m_Program.scenes.session.demo_num != 0) {
        Opening_BeginDemoReturn(Input_Sense(input));
    } else {
        Opening_BeginProgram();
        Opening_Update(false, Input_Sense(input), Input_LogoKey(input));
    }
}

static void M_UpdateGameOver(const INPUT_SAMPLE *input);

static void M_UpdateRegistration(const INPUT_SAMPLE *const input)
{
    const HIGH_SCORE_ENTRY_EVENTS event = Scores_UpdateEntry(input);
    if (event.save_section) {
        m_Program.scenes.save_scores = true;
    }
    if (event.result == HIGH_SCORE_ENTRY_COMPLETE) {
        if (m_Program.scenes.scene == PROGRAM_SCENE_ENDING_REGISTRATION) {
            M_Opening(input);
        } else {
            GameOver_Resume();
            m_Program.scenes.scene = PROGRAM_SCENE_GAME_OVER;
            M_UpdateGameOver(input);
        }
    }
}

static void M_Registration(const INPUT_SAMPLE *const input, const bool ending)
{
    if (!ending) {
        Score_Set(m_Program.scenes.session.score);
    }
    Palette_SetTone(50);
    const uint32_t date = input->date != 0 ? input->date : 19000101;
    const SCORE_RUN run = {
        .score = m_Program.scenes.session.score,
        .stage = ending ? 127 : (uint8_t)(m_Program.scenes.session.stage + 1),
        .shot_type = m_Program.scenes.session.shot_type,
        .year = (int16_t)(date / 10000),
        .day = (uint8_t)(date % 100),
        .month = (uint8_t)(date / 100 % 100),
    };
    Scores_BeginEntry(
        &m_Program.scenes.scores.sections[m_Program.scenes.session.rank], &run,
        ending, input);
    m_Program.scenes.scene =
        ending ? PROGRAM_SCENE_ENDING_REGISTRATION : PROGRAM_SCENE_REGISTRATION;
    M_UpdateRegistration(input);
}

static void M_UpdateGameOver(const INPUT_SAMPLE *const input)
{
    const GAME_OVER_EVENT event = GameOver_Update(Input_Sense(input));
    if (event == GAME_OVER_NAME) {
        M_Registration(input, false);
    } else if (event == GAME_OVER_RESUME || event == GAME_OVER_EXIT) {
        Gameplay_EndCredit(event == GAME_OVER_RESUME);
        if (event == GAME_OVER_RESUME) {
            m_Program.scenes.scene = PROGRAM_SCENE_GAMEPLAY;
        } else {
            M_Opening(input);
        }
    }
}

static void M_EnterEnding(void)
{
    Wait_BeginProgram();
    Draw_ClipReset();
    m_Program.display.gaiji = m_Program.assets.ending.gaiji;
    HIGH_SCORE_CLEARS clears;
    Saves_GetClears(&m_Program.scenes.scores, &clears);
    Ending_Begin(
        &m_Program.assets.ending, &m_Program.scenes.session, M_StoryAudio,
        nullptr, clears.extra_unlocked);
    m_Program.scenes.scene = PROGRAM_SCENE_ENDING;
}

static void M_Ending(const bool extra)
{
    if (!extra) {
        Palette_SetTone(0);
        if (m_Program.scenes.session.continues_used == 0) {
            m_Program.scenes.save_scores =
                Saves_RecordClear(
                    &m_Program.scenes.scores,
                    m_Program.scenes.session.shot_type, false,
                    m_Program.scenes.session.continues_used)
                >= 0;
        }
    } else {
        Score_Commit();
    }
    m_Program.scenes.session.score = Scores_MainScore(
        g_Score->value, m_Program.scenes.session.continues_used);
    m_Program.scenes.session.highest_score =
        m_Program.scenes.session.highest_score > g_Score->value
        ? m_Program.scenes.session.highest_score
        : g_Score->value;
    m_Program.scenes.session.lives = g_Score->lives;
    m_Program.scenes.session.bombs = g_Score->bombs;
    if (m_Program.scenes.session.rank != SESSION_EXTRA_RANK) {
        m_Program.scenes.session.skill = Performance_Skill(
            m_Program.scenes.session.rank,
            m_Program.scenes.session.continues_used);
    }
    M_EnterEnding();
}

static void M_BeginBonus(const INPUT_SAMPLE *const input)
{
    const STAGE_BONUS_RUN run = {
        .rank = m_Program.scenes.session.rank,
        .performance = g_Performance->value,
        .point_items = g_Items->point_count,
        .bombs_used = g_Bomb->stage_bombs,
        .misses = g_Miss->stage_misses,
        .start_bombs = m_Program.scenes.session.start_bombs,
        .start_lives = m_Program.scenes.session.start_lives,
        .sigma_frames = g_Stage->world.extra_boss_frames,
    };
    const STAGE_BONUS_RESULT result = Bonus_Begin(
        &m_Program.assets.gameplay.bonus, &run,
        m_Program.scenes.session.stage == 5,
        m_Program.scenes.session.stage < 2
                || m_Program.scenes.session.stage == 5
            ? 2
            : 1,
        input);
    Stage_SetKeys(result.keys);
    m_Program.scenes.scene = PROGRAM_SCENE_BONUS;
}

static void M_UpdateBonus(const INPUT_SAMPLE *const input)
{
    if (!Bonus_Update(input)) {
        return;
    }
    if (m_Program.scenes.session.stage == 5) {
        m_Program.scenes.save_scores =
            Saves_RecordClear(
                &m_Program.scenes.scores, m_Program.scenes.session.shot_type,
                true, m_Program.scenes.session.continues_used)
            >= 0;
        Score_ClearDelta();
        m_Program.scenes.session.stage = 127;
        M_Ending(true);
        return;
    }
    Hud_BeginWipe(&m_Program.scenes.stage_leave, true);
    m_Program.scenes.scene = PROGRAM_SCENE_STAGE_LEAVE;
}

static void M_UpdateStageLeave(void)
{
    if (!Hud_UpdateWipe(&m_Program.scenes.stage_leave)) {
        return;
    }
    Score_ClearDelta();
    const uint8_t completed_stage = m_Program.scenes.session.stage;
    m_Program.scenes.session.stage++;
    if (completed_stage < 2) {
        Effects_SetSparkDrift(0);
    }
    if (completed_stage == 0) {
        Effects_StopLightning();
    }
    M_FadeAudio(40);
    Draw_ClipReset();
    Gameplay_BeginStage(
        &m_Program.assets.stages[m_Program.scenes.session.stage],
        &m_Program.assets.stage_patterns[m_Program.scenes.session.stage],
        &m_Program.assets.bombs[m_Program.scenes.session.shot_type]);
    m_Program.scenes.scene = PROGRAM_SCENE_GAMEPLAY;
}

static bool M_Update(const void *const input)
{
    const INPUT_SAMPLE *const raw = input;
    const bool edge = VSync_Advance(&m_Program.clock);
    if (edge) {
        Text_DisplayVSync(&m_Program.display.text);
        if (g_ProgramHooks.on_vsync != nullptr) {
            g_ProgramHooks.on_vsync(g_ProgramHooks.arg);
        }
        Wait_VSync();
    }
    for (size_t i = 0; i < raw->clock_count; i++) {
        if (raw->clocks[i].key == INPUT_TIME_SCANOUT_KEY) {
            Text_DisplayClock(
                &m_Program.display.text, raw->clocks[i].microseconds);
            break;
        }
    }
    bool text_visible = m_Program.display.text.visible;
    if (m_Program.scenes.scene == PROGRAM_SCENE_BONUS) {
        M_UpdateBonus(raw);
    } else if (m_Program.scenes.scene == PROGRAM_SCENE_STAGE_LEAVE) {
        M_UpdateStageLeave();
    } else if (m_Program.scenes.scene == PROGRAM_SCENE_GAME_OVER) {
        M_UpdateGameOver(raw);
    } else if (
        m_Program.scenes.scene == PROGRAM_SCENE_REGISTRATION
        || m_Program.scenes.scene == PROGRAM_SCENE_ENDING_REGISTRATION) {
        M_UpdateRegistration(raw);
    } else if (m_Program.scenes.scene == PROGRAM_SCENE_ENDING) {
        const bool music_active = m_Program.audio.sound.active;
        if (music_active) {
            Audio_Advance(INPUT_TIME_MEASURE);
        }
        const uint16_t measure =
            music_active ? Pmd_Measure(m_Program.audio.pmd) : 0;
        if (Ending_Update(raw, music_active, measure)) {
            M_Registration(raw, true);
        }
    } else if (m_Program.scenes.scene == PROGRAM_SCENE_GAMEPLAY) {
        const GAMEPLAY_RESULT result = Gameplay_Update(raw);
        if (result == GAMEPLAY_ENDING) {
            M_Ending(false);
        } else if (result == GAMEPLAY_DEMO_END) {
            M_Opening(raw);
        } else if (
            result == GAMEPLAY_CLEAR
            && (m_Program.scenes.session.stage < 4
                || m_Program.scenes.session.stage == 5)) {
            M_BeginBonus(raw);
        } else if (result != GAMEPLAY_RUNNING) {
            Score_Commit();
            m_Program.scenes.session.score = Scores_MainScore(
                g_Score->value, m_Program.scenes.session.continues_used);
            m_Program.scenes.session.lives = g_Score->lives;
            m_Program.scenes.session.bombs = g_Score->bombs;
            m_Program.scenes.session.start_power = (int8_t)g_Player->power;
            GameOver_Begin(&m_Program.scenes.session);
            m_Program.scenes.scene = PROGRAM_SCENE_GAME_OVER;
        }
    } else {
        const bool skip = Input_LogoKey(raw);
        const OPENING_EVENTS opening =
            Opening_Update(edge, Input_Sense(raw), skip);
        const MAIN_MENU_EVENTS events = opening.menu;
        text_visible &= !opening.hide_text;
        if (events.quit) {
            return false;
        }
        if (events.action == MAIN_MENU_START || events.action == MAIN_MENU_EXTRA
            || events.action == MAIN_MENU_DEMO) {
            const bool demo = events.action == MAIN_MENU_DEMO;
            if (demo) {
                Session_BeginDemo(
                    &m_Program.scenes.session, &g_Settings, events.demo);
                Session_ConfigureDemo(&m_Program.scenes.session);
                m_Program.scenes.save_settings = true;
                Opening_DemoStarted(events.demo);
            }
            if (!demo) {
                M_FadeAudio(15);
            }
            if (!demo && g_ProgramHooks.on_start != nullptr) {
                g_ProgramHooks.on_start(
                    g_ProgramHooks.arg, &m_Program.scenes.session);
            }
            if (m_Program.scenes.session.stage == 127) {
                M_EnterEnding();
            } else {
                const GAMEPLAY_MUSIC music = M_GameplayAudio(demo);
                Wait_BeginProgram();
                const TRAM_FONT font = Fonts_Tram(&m_Program.display.font);
                static const uint8_t no_slack[BOMB_TAIL_SLACK];
                Sprites_BuildBombTail(
                    &font, demo, demo ? no_slack : m_Program.assets.bomb_slack,
                    m_Program.assets.bomb_tail);
                if (demo) {
                    Sprites_DemoBombSlack(
                        &m_Program.assets.gameplay.patterns,
                        m_Program.assets.bomb_slack);
                }
                m_Program.display.gaiji = m_Program.assets.gameplay.gaiji;
                Draw_ClipReset();
                Gameplay_Begin(
                    &m_Program.scenes.session, &m_Program.assets.gameplay,
                    &music,
                    demo ? &m_Program.assets.demos[events.demo - 1] : nullptr,
                    m_Program.scenes.scores
                        .sections[m_Program.scenes.session.rank]
                        .records[0]
                        .score,
                    g_Settings.fix_bomb_transition_overread,
                    m_Program.assets.bomb_tail);
                Gameplay_BeginStage(
                    &m_Program.assets.stages[m_Program.scenes.session.stage],
                    &m_Program.assets
                         .stage_patterns[m_Program.scenes.session.stage],
                    &m_Program.assets
                         .bombs[m_Program.scenes.session.shot_type]);
                m_Program.scenes.scene = PROGRAM_SCENE_GAMEPLAY;
            }
        } else if (events.action != MAIN_MENU_NONE) {
            m_Program.scenes.request = events.action;
            return false;
        }
    }
    Audio_End();
    if (Audio_Failed()) {
        return false;
    }
    const TRAM_FONT font = Fonts_Tram(&m_Program.display.font);
    Present_Draw(
        text_visible, &m_Program.display.gaiji, &font,
        m_Program.display.text.first_cell,
        Text_DisplayBlinkVisible(&m_Program.display.text));
    return true;
}

static bool M_FinishTick(void)
{
    if (!m_Program.initialized) {
        return true;
    }
    bool success = true;
    if (m_Program.scenes.save_scores) {
        m_Program.scenes.save_scores = false;
        success = Result_Log(
            Saves_SaveScores(Shell_GetUserFiles(), &m_Program.scenes.scores),
            LOG_LEVEL_ERROR);
    }
    if (m_Program.scenes.save_settings) {
        m_Program.scenes.save_settings = false;
        Shell_RequestSaveSettings();
    }
    if (Audio_Failed()) {
        const RESULT error = Audio_TakeError();
        Result_Log(error, LOG_LEVEL_ERROR);
        success = false;
    }
    if (m_Program.scenes.request != MAIN_MENU_NONE) {
        static const char *const names[] = {
            "",        "gameplay",   "Extra",        "high scores",
            "options", "music room", "demo playback"
        };
        LOG_ERROR(
            "cannot open %s: its assets are not loaded",
            names[m_Program.scenes.request]);
        m_Program.scenes.request = MAIN_MENU_NONE;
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
    if (m_Program.display.font_saved) {
        m_Program.display.gaiji = m_Program.display.saved_gaiji;
        m_Program.display.font_saved = false;
    }
    Present_Close();
    Fonts_Close(&m_Program.display.font);
    Audio_InitClock(nullptr, nullptr, nullptr);
    Audio_Free(m_Program.audio.game);
    m_Program.audio.game = nullptr;
    if (m_Program.audio.pmd != nullptr) {
        Pmd_Stop(m_Program.audio.pmd);
    }
    Audio_InitEffects(nullptr);
    m_Program.audio.pmd = nullptr;
    Arena_Free(&m_Program.assets.arena);
    Gameplay_Shutdown();
    Opening_Shutdown();
    Bonus_Init();
    memset(
        &m_Program.scenes.stage_leave, 0, sizeof(m_Program.scenes.stage_leave));
    Ending_Init();
    Scores_InitEntry();
    GameOver_Init();
    m_Program.scenes.save_scores = m_Program.scenes.save_settings = false;
    memset(&m_Program.assets.gameplay, 0, sizeof(m_Program.assets.gameplay));
    memset(m_Program.assets.demos, 0, sizeof(m_Program.assets.demos));
    memset(&m_Program.assets.music, 0, sizeof(m_Program.assets.music));
    memset(
        m_Program.assets.stage_patterns, 0,
        sizeof(m_Program.assets.stage_patterns));
    memset(m_Program.assets.stages, 0, sizeof(m_Program.assets.stages));
    memset(m_Program.assets.bombs, 0, sizeof(m_Program.assets.bombs));
    memset(m_Program.assets.bomb_tail, 0, sizeof(m_Program.assets.bomb_tail));
    memset(m_Program.assets.bomb_slack, 0, sizeof(m_Program.assets.bomb_slack));
    memset(&m_Program.assets.ending, 0, sizeof(m_Program.assets.ending));
    m_Program.scenes.scene = PROGRAM_SCENE_OPENING;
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
        .scene = m_Program.scenes.scene,
        .frame = m_Program.scenes.session.frame,
        .stage = m_Program.scenes.session.stage,
        .reduce_effects = m_Program.scenes.session.reduce_effects,
        .ending_program = m_Program.scenes.scene == PROGRAM_SCENE_ENDING
            || m_Program.scenes.scene == PROGRAM_SCENE_ENDING_REGISTRATION,
        .opening = Opening_GetSample(),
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
