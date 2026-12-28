#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/boss.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/gameplay.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/player.h"
#include "th05/scene.h"
#include "th05/score.h"
#include "th05/settings.h"
#include "th05/shot_pool.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

// Runs MAIN's loop on the real owners with small authored assets, and
// fakes the audio and save processes it owns.

typedef enum {
    EVENT_NONE,
    EVENT_PAUSE,
    EVENT_OUT_OF_LIVES,
    EVENT_ABORT_GAME,
    EVENT_DONE,
    EVENT_DIALOGUE,
} EVENT;

typedef struct {
    EVENT event;
    STAGE stage;
    RUN_STATISTICS statistics;
} EVENTS;

static EVENT m_Event;
static GAMEPLAY_ASSETS m_Assets;
static SESSION *m_Session;
static uint8_t m_Patterns[256 * 640];
static SPRITE_PIXEL m_Eye[288 * 130];
static uint8_t m_Tiles[256 * 256];
static uint8_t m_Actions[20000];
static uint8_t m_Focus[20000];
static uint8_t m_Order[64];
static uint8_t m_Speeds[65];
static const uint8_t m_Bytecode[] = { 0 };
static const MAP_SECTION m_Map;
static const STAGE_WAVE m_Wave = { .frame = 60000, .spawn_count = 1 };
static const STAGE_SPAWN m_Spawn = { .item = 0xff };
static unsigned m_AudioBegins;
static unsigned m_AudioEnds;
static unsigned m_SaveBegins;
static unsigned m_SaveEnds;
static MUSIC_ID m_Songs[4];
static unsigned m_SongCount;
static int8_t m_LastFade;

void Scene_Notify(const SCENE_EVENT event)
{
    switch (event) {
    case SCENE_EVENT_PAUSE:
        m_Event = EVENT_PAUSE;
        break;
    case SCENE_EVENT_OUT_OF_LIVES:
        m_Event = EVENT_OUT_OF_LIVES;
        break;
    case SCENE_EVENT_ABORT_GAME:
        m_Event = EVENT_ABORT_GAME;
        break;
    case SCENE_EVENT_DIALOGUE:
        m_Event = EVENT_DIALOGUE;
        break;
    case SCENE_EVENT_DONE:
        m_Event = EVENT_DONE;
        break;
    default:
        CHECK(false);
    }
}

RESULT Audio_BeginProcess(const PROGRAM_KIND program, const SETTINGS *settings)
{
    CHECK_EQ_INT(program, PROGRAM_MAIN);
    m_AudioBegins++;
    return OK;
}

void Audio_EndProcess(void)
{
    m_AudioEnds++;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK(m_SongCount < ARRAY_SIZE(m_Songs));
    if (m_SongCount < ARRAY_SIZE(m_Songs)) {
        m_Songs[m_SongCount++] = song;
    }
}

void Audio_StartSong(void)
{
}

void Audio_StopSong(void)
{
}

void Audio_FadeSong(const int8_t speed)
{
    m_LastFade = speed;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}

void HighScores_BeginProcess(const PROGRAM_KIND program)
{
    CHECK_EQ_INT(program, PROGRAM_MAIN);
    m_SaveBegins++;
}

void HighScores_EndProcess(void)
{
    m_SaveEnds++;
}

void HighScores_LoadTop(
    const CHARACTER character, const uint8_t rank, uint8_t out[8])
{
    memset(out, 0, 8);
}

static BFNT_PATTERN_BANK M_Patterns(
    const uint16_t width, const uint16_t height, const uint16_t count)
{
    return (BFNT_PATTERN_BANK) {
        .width = width,
        .height = height,
        .count = count,
        .bytes = m_Patterns,
    };
}

// Gives every stage one map section scrolled 64 times at speed, then the
// stop.
static void M_SetSpeed(const uint8_t speed)
{
    memset(m_Speeds, speed, ARRAY_SIZE(m_Order));
    m_Speeds[ARRAY_SIZE(m_Order)] = 0;
}

static void M_InitStage(GAMEPLAY_STAGE_ASSETS *const stage, const STAGE index)
{
    stage->patterns = M_Patterns(32, 32, 256 - GAMEPLAY_STAGE_FIRST - 16);
    stage->tiles = (TILE_IMAGES) { .count = 256, .pixels = m_Tiles };
    stage->map = (STAGE_MAP) {
        .sections = &m_Map,
        .count = 1,
        .required_tile_count = 1,
    };
    stage->script = (STAGE_SCRIPT) {
        .storage = m_Bytecode,
        .storage_size = sizeof(m_Bytecode),
        .order = m_Order,
        .order_count = ARRAY_SIZE(m_Order),
        .speeds = m_Speeds,
        .speed_count = ARRAY_SIZE(m_Speeds),
        .scripts = { { .bytes = m_Bytecode, .size = 1 } },
        .script_count = 1,
        .waves = &m_Wave,
        .wave_count = 1,
        .spawns = &m_Spawn,
        .spawn_count = 1,
    };
    stage->boss.intro = M_Patterns(32, 32, 16);
    stage->boss.sprites[0] = M_Patterns(32, 32, 64);
    stage->boss.sprite_banks = 1;
    stage->boss.stage = index;
    stage->boss.backdrop = (SPRITE_BANK) {
        .width = 288,
        .height = 130,
        .count = 1,
        .pixels = m_Eye,
    };
}

static void M_Init(void)
{
    m_Event = EVENT_NONE;
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(m_Eye, 0, sizeof(m_Eye));
    memset(m_Tiles, 3, sizeof(m_Tiles));
    memset(m_Actions, 0, sizeof(m_Actions));
    memset(m_Focus, 0, sizeof(m_Focus));
    M_SetSpeed(16);
    m_Assets.eye = (SPRITE_BANK) {
        .width = 288,
        .height = 130,
        .count = 1,
        .pixels = m_Eye,
    };
    m_Assets.death = M_Patterns(48, 48, 1);
    m_Assets.large_patterns = M_Patterns(32, 32, 16);
    m_Assets.bomb_patterns[0] = M_Patterns(16, 16, 1);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        m_Assets.heroes[character] = M_Patterns(32, 48, 3);
        m_Assets.small_patterns[character] = M_Patterns(16, 16, 159);
        m_Assets.bombs[character].patterns = &m_Assets.bomb_patterns[0];
        m_Assets.bombs[character].first = GAMEPLAY_BOMB_FIRST;
        m_Assets.bombs[character].picture = m_Assets.eye;
    }
    for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
        M_InitStage(&m_Assets.stages[stage], stage);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Assets.demos); i++) {
        const bool extra = i == SESSION_DEMO_COUNT - 1;
        m_Assets.demos[i] = (DEMO_DATA) {
            .actions = m_Actions,
            .focus = m_Focus,
            .frame_count = extra ? 20000 : 5000,
        };
    }
    m_Assets.extra_demo_end = (DEMO_DATA) {
        .actions = m_Actions,
        .focus = m_Focus,
        .frame_count = 5000,
    };
    m_Assets.extra_patterns = M_Patterns(16, 16, 143);
    m_AudioBegins = m_AudioEnds = m_SaveBegins = m_SaveEnds = 0;
    m_SongCount = 0;
    m_LastFade = 0;
    Input_Clear();
    const SETTINGS settings = { .difficulty = 1, .lives = 3, .bombs = 2 };
    Settings_Set(&settings);
    Session_Init();
    m_Session = TestSession_Edit();
    Session_BeginNormal(CHARACTER_REIMU);
    Wait_BeginApplication();
    Wait_BeginProgram();
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Text_InitRam();
}

// Starts the session's next demo, as OP's idle timeout does.
static void M_InitDemo(const bool extra)
{
    M_Init();
    Session_PrepareDemo(extra);
    Session_BeginDemo();
}

static void M_End(void)
{
    Gameplay_End();
    CHECK_EQ_INT(m_AudioBegins, m_AudioEnds);
    CHECK_EQ_INT(m_SaveBegins, m_SaveEnds);
    Text_ShutdownRam();
    Video_Shutdown();
}

static EVENTS M_Update(const INPUT_SAMPLE *const sample)
{
    CHECK(Result_Log(Gameplay_Update(sample), LOG_LEVEL_ERROR));
    EVENTS events = { .event = m_Event, .stage = m_Session->stage };
    Gameplay_GetStatistics(&events.statistics);
    return events;
}

// Runs the stage setup through the eye catch's fade in, its fade out and
// the stage's first full-tone page.
static void M_RunSetup(const INPUT_SAMPLE *const sample)
{
    CHECK_EQ_INT(M_Update(sample).event, EVENT_NONE);
    for (unsigned step = 0; step < 3; step++) {
        const bool bright = step != 1;
        unsigned edges = 0;
        while ((g_Palette->tone == 100) != bright && edges < 1000) {
            Wait_VSync();
            edges++;
            CHECK_EQ_INT(M_Update(sample).event, EVENT_NONE);
        }
        CHECK(edges < 1000);
    }
}

// Runs one edge per frame until an event, at most limit frames.
static EVENTS M_RunUntilEvent(
    const INPUT_SAMPLE *const sample, const unsigned limit)
{
    EVENTS events = {};
    for (unsigned i = 0; i < limit && events.event == EVENT_NONE; i++) {
        Wait_VSync();
        events = M_Update(sample);
    }
    return events;
}

// Runs like M_RunUntilEvent with the player kept invincible.
static EVENTS M_RunInvincible(
    const INPUT_SAMPLE *const sample, const unsigned limit)
{
    EVENTS events = {};
    for (unsigned i = 0; i < limit && events.event == EVENT_NONE; i++) {
        Player_SetInvincibility(255);
        Wait_VSync();
        events = M_Update(sample);
    }
    return events;
}

TEST(failed_begin_releases_only_acquired_processes)
{
    M_Init();
    m_Session->character = CHARACTER_COUNT;
    CHECK(!Result_Ignore(Gameplay_Begin(&m_Assets)));
    CHECK_EQ_INT(m_AudioBegins, 0);
    CHECK_EQ_INT(m_SaveBegins, 0);
    M_End();
}

TEST(stage_start_registers_the_bmt_after_the_stage_patterns)
{
    // The fixture's stage patterns and BMT fill the pattern table; one
    // more BMT sprite no longer fits.
    M_Init();
    m_Assets.stages[STAGE_ONE].boss.intro.count++;
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    const INPUT_SAMPLE released = {};
    bool failed = false;
    for (unsigned edge = 0; edge < 1000 && !failed; edge++) {
        Wait_VSync();
        failed = !Result_Ignore(Gameplay_Update(&released));
    }
    CHECK(failed);
    M_End();
}

TEST(setup_fades_the_eye_in_and_out_then_starts_the_song_and_frames)
{
    M_Init();
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    CHECK_EQ_INT(g_Gameplay->rank, 1);
    const INPUT_SAMPLE released = {};
    M_RunSetup(&released);
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Songs[0], MUSIC_ST00);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(g_WaitVSync->count2 >= 128);
    // The loop's one-frame delay also serves the first frame's wait, as
    // the original's frame_delay(1) leaves vsync_Count1 at 1: the first
    // edge runs two frames.
    EVENTS events = M_Update(&released);
    CHECK_EQ_INT(events.statistics.frames, 0);
    for (uint32_t frame = 1; frame <= 3; frame++) {
        Wait_VSync();
        events = M_Update(&released);
        CHECK_EQ_INT(events.event, EVENT_NONE);
        CHECK_EQ_INT(events.statistics.frames, frame + 1);
        CHECK_EQ_INT(g_Gameplay->frame, frame);
    }
    const INPUT_SAMPLE pause = { .cancel = true };
    events = M_RunUntilEvent(&pause, 200);
    CHECK_EQ_INT(events.event, EVENT_PAUSE);
    const uint32_t frames = events.statistics.frames;
    m_Event = EVENT_NONE;
    Gameplay_ResumePause(true);
    Wait_VSync();
    events = M_Update(&released);
    CHECK_EQ_INT(events.event, EVENT_ABORT_GAME);
    CHECK_EQ_INT(events.statistics.frames, frames + 1);
    M_End();
}

TEST(losing_the_last_life_yields_game_over_and_continue_resumes)
{
    M_Init();
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    const INPUT_SAMPLE released = {};
    M_RunSetup(&released);
    M_Update(&released);
    Player_SetInvincibility(0);
    Player_MarkHit();
    Session_SetResources(1, 0);
    const EVENTS events = M_RunUntilEvent(&released, 100);
    CHECK_EQ_INT(events.event, EVENT_OUT_OF_LIVES);
    CHECK_EQ_INT(M_Update(&released).event, EVENT_OUT_OF_LIVES);
    Session_SetResources(3, 2);
    Score_Continue();
    m_Event = EVENT_NONE;
    Gameplay_ResumeGameOver();
    CHECK_EQ_INT(M_Update(&released).event, EVENT_NONE);
    M_End();
}

// The runner keeps the fight right after its eight-byte view.
static BOSS_FIGHT *M_Fight(void)
{
    static_assert(sizeof(BOSS) == 8 && _Alignof(BOSS_FIGHT) <= 4);
    return (BOSS_FIGHT *)((char *)g_Boss + sizeof(BOSS));
}

TEST(a_cleared_stage_awards_its_bonus_and_starts_the_next_stage)
{
    M_Init();
    M_SetSpeed(64);
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    const INPUT_SAMPLE shot = { .shot = true };
    M_RunSetup(&shot);
    // Full power fells the boss in a fraction of the frames.
    ShotPool_SetPower(128);
    ShotPool_RefreshLevel();
    EVENTS events = {};
    unsigned dialogues = 0;
    for (unsigned i = 0; i < 40000 && m_Session->stage == STAGE_ONE; i++) {
        Player_SetInvincibility(255);
        // Each of Sara's phases ends at the first hit past its HP fill.
        BOSS_STATE *const boss = &M_Fight()->state;
        if (dialogues == 1 && boss->phase > BOSS_PHASE_ENTRANCE
            && boss->phase < BOSS_PHASE_EXPLODE_SMALL
            && boss->hp > boss->end_hp + 1) {
            boss->hp = boss->end_hp + 1;
        }
        Wait_VSync();
        events = M_Update(&shot);
        if (events.event == EVENT_DIALOGUE) {
            // The pre-boss dialogue swaps the stage's patterns for BB1.
            if (dialogues++ == 0) {
                CHECK(Result_Ignore(Gameplay_ClearStagePatterns()));
                CHECK(Result_Ignore(Gameplay_AppendBossPatterns(0)));
            }
            m_Event = EVENT_NONE;
            Gameplay_ResumeDialogue();
            continue;
        }
        CHECK_EQ_INT(events.event, EVENT_NONE);
    }
    CHECK_EQ_INT(dialogues, 2);
    CHECK_EQ_INT(m_Session->stage, STAGE_TWO);
    CHECK_EQ_INT(m_LastFade, 10);
    unsigned digits = 0;
    for (size_t i = 0; i < ARRAY_SIZE(events.statistics.score); i++) {
        digits += events.statistics.score[i];
    }
    CHECK(digits != 0);
    M_RunSetup(&shot);
    CHECK_EQ_INT(m_SongCount, 2);
    CHECK_EQ_INT(m_Songs[1], MUSIC_ST01);
    M_End();
}

TEST(stage_demo_plays_its_recording_while_only_movement_keys_are_held)
{
    M_InitDemo(false);
    CHECK_EQ_INT(m_Session->demo, 1);
    M_SetSpeed(1);
    memset(m_Actions, GAME_KEY_UP, sizeof(m_Actions));
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    CHECK_EQ_INT(m_Session->stage, STAGE_FOUR);
    CHECK_EQ_INT(g_Gameplay->rank, 3);
    const INPUT_SAMPLE left = { .left = true };
    M_RunSetup(&left);
    // Stage demos keep OP's song.
    CHECK_EQ_INT(m_SongCount, 0);
    M_Update(&left);
    const MATH16_VECTOR start = g_Player->position;
    for (uint16_t frame = 0; frame < 6; frame++) {
        Wait_VSync();
        CHECK_EQ_INT(M_Update(&left).event, EVENT_NONE);
    }
    // The recording's Up replaces the held Left.
    CHECK_EQ_INT(g_Player->position.x, start.x);
    CHECK(g_Player->position.y < start.y);
    const INPUT_SAMPLE bomb = { .bomb = true };
    Wait_VSync();
    CHECK_EQ_INT(M_Update(&bomb).event, EVENT_NONE);
    CHECK_EQ_INT(g_Palette->tone, 100);
    // Each of the fade's tone steps takes eight edges.
    unsigned edges = 0;
    while (g_Palette->tone == 100 && edges < 100) {
        Wait_VSync();
        edges++;
        CHECK_EQ_INT(M_Update(&bomb).event, EVENT_NONE);
    }
    CHECK_EQ_INT(edges, 9);
    CHECK_EQ_INT(g_Palette->tone, 94);
    const EVENTS events = M_RunUntilEvent(&bomb, 200);
    CHECK_EQ_INT(events.event, EVENT_DONE);
    CHECK_EQ_INT(g_Palette->tone, 0);
    M_End();
}

TEST(stage_demo_fades_out_four_frames_before_its_recording_ends)
{
    M_InitDemo(false);
    M_SetSpeed(1);
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    const INPUT_SAMPLE released = {};
    M_RunSetup(&released);
    M_Update(&released);
    const EVENTS events = M_RunInvincible(&released, 6000);
    CHECK_EQ_INT(events.event, EVENT_DONE);
    CHECK_EQ_INT(g_Gameplay->frame, 4996);
    M_End();
}

TEST(extra_demo_plays_the_extra_stage_and_its_song_past_frame_4996)
{
    M_InitDemo(true);
    CHECK_EQ_INT(m_Session->demo, SESSION_DEMO_COUNT);
    M_SetSpeed(1);
    CHECK(Result_Ignore(Gameplay_Begin(&m_Assets)));
    CHECK_EQ_INT(m_Session->stage, STAGE_EXTRA);
    CHECK_EQ_INT(g_Gameplay->rank, 4);
    const INPUT_SAMPLE released = {};
    M_RunSetup(&released);
    CHECK_EQ_INT(m_SongCount, 1);
    CHECK_EQ_INT(m_Songs[0], MUSIC_ST06);
    M_Update(&released);
    const EVENTS events = M_RunInvincible(&released, 5100);
    CHECK_EQ_INT(events.event, EVENT_NONE);
    CHECK(g_Gameplay->frame > 5000);
    M_End();
}
