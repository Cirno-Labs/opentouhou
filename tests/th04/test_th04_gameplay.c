#include "tests/test.h"
#include "tests/th04/fakes/gameplay.h"
#include "th04/audio.h"
#include "th04/background.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/player.h"
#include "th04/random.h"
#include "th04/saves.h"
#include "th04/scene.h"
#include "th04/score.h"

static GAMEPLAY_EVENT m_Event;

void Scene_Notify(const SCENE_EVENT event)
{
    switch (event) {
    case SCENE_EVENT_PAUSE:
        m_Event = GAMEPLAY_PAUSE;
        break;
    case SCENE_EVENT_OPEN_GAME_OVER:
        m_Event = GAMEPLAY_GAME_OVER;
        break;
    case SCENE_EVENT_OPEN_DIALOGUE:
        m_Event = GAMEPLAY_DIALOGUE_BEFORE_BOSS;
        break;
    case SCENE_EVENT_OPEN_DIALOGUE_BAD:
        m_Event = GAMEPLAY_DIALOGUE_BAD_ENDING;
        break;
    case SCENE_EVENT_OPEN_MAIN_END_FADE:
        m_Event = GAMEPLAY_ENDING;
        break;
    case SCENE_EVENT_RETURN_OPENING:
        m_Event = GAMEPLAY_RETURN_OPENING;
        break;
    default:
        CHECK(false);
    }
}

static GAMEPLAY_ASSETS m_Assets;
static SESSION m_Session;
static WAIT_CLOCK m_Clock;
static INPUT_FRAME m_Input;
static uint8_t m_Patterns[100 * 640];
static SPRITE_PIXEL m_Pixels[384 * 274];
static uint8_t m_Tiles[256];
static const uint8_t m_Order[] = { 0, 0, 0, 0, 0, 0 };
static const uint8_t m_Speeds[] = { 1, 1, 1, 1, 1, 1, 0 };
static const uint8_t m_Bytecode[] = { 0 };
static const MAP_SECTION m_Map;
static const STAGE_WAVE m_Wave = { .frame = 60000, .spawn_count = 1 };
static const STAGE_SPAWN m_Spawn = { .item = 0xff };
static unsigned m_AudioBegins;
static unsigned m_AudioEnds;
static unsigned m_SaveBegins;
static unsigned m_SaveEnds;
static unsigned m_Songs;
static bool m_FailScore;
static uint8_t m_LastScoreRank;
static const char *m_ExpectedSong;
static const uint8_t m_FinalBody[54 * 2880];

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

RESULT Audio_LoadSong(const char *const base)
{
    CHECK_EQ_STR(base, m_ExpectedSong);
    m_Songs++;
    return OK;
}

void Audio_StartSong(void)
{
}

void Audio_FadeSong(int8_t speed)
{
}

void Audio_PlayEffect(int16_t id)
{
}

void Audio_UpdateEffects(void)
{
}

void Saves_BeginProcess(const PROGRAM_KIND program)
{
    CHECK_EQ_INT(program, PROGRAM_MAIN);
    m_SaveBegins++;
}

void Saves_EndProcess(void)
{
    m_SaveEnds++;
}

RESULT Saves_LoadHighScore(CHARACTER character, uint8_t rank, uint8_t out[8])
{
    m_LastScoreRank = rank;
    FAIL_IF(m_FailScore, "Authored high score failure");
    memset(out, 0, 8);
    return OK;
}

static PATTERN_BANK M_Patterns(
    const uint16_t width, const uint16_t height, const uint16_t count)
{
    return (PATTERN_BANK) {
        .width = width,
        .height = height,
        .count = count,
        .bytes = m_Patterns,
    };
}

static void M_Init(void)
{
    m_Event = GAMEPLAY_RUNNING;
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(m_Pixels, 0, sizeof(m_Pixels));
    for (size_t i = 0; i < ARRAY_SIZE(m_Pixels); i++) {
        m_Pixels[i].color = 2;
    }
    memset(m_Tiles, 3, sizeof(m_Tiles));
    for (size_t i = 0; i < ARRAY_SIZE(m_Assets.eyes); i++) {
        m_Assets.eyes[i] = (SPRITE_BANK) {
            .width = 384,
            .height = 176,
            .count = 1,
            .pixels = m_Pixels,
        };
    }
    m_Assets.death = M_Patterns(48, 48, 1);
    m_Assets.large_patterns = M_Patterns(32, 32, 24);
    m_Assets.small_patterns = M_Patterns(16, 16, 100);
    for (size_t i = 0; i < 2; i++) {
        m_Assets.heroes[i] = M_Patterns(32, 48, 3);
        m_Assets.bombs[i].small_patterns = &m_Assets.small_patterns;
        m_Assets.bombs[i].picture = (SPRITE_BANK) {
            .width = 384,
            .height = 274,
            .count = 1,
            .pixels = m_Pixels,
        };
    }
    GAMEPLAY_STAGE_ASSETS *const stage = &m_Assets.stages[0];
    stage->patterns = M_Patterns(32, 32, 1);
    stage->boss.intro = M_Patterns(32, 32, 1);
    stage->boss.backdrop = m_Assets.bombs[0].picture;
    stage->tiles = (TILE_IMAGES) { .count = 1, .pixels = m_Tiles };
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
    m_AudioBegins = m_AudioEnds = m_SaveBegins = m_SaveEnds = m_Songs = 0;
    m_FailScore = false;
    m_ExpectedSong = "ST00";
    memset(&m_Input, 0, sizeof(m_Input));
    const SETTINGS settings = { .rank = 1, .lives = 3, .bombs = 2 };
    Session_Init(&m_Session, &settings);
    Session_BeginNormal(&m_Session, CHARACTER_REIMU, SHOT_A);
    Wait_Init(&m_Clock);
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
}

static void M_End(void)
{
    Gameplay_End();
    CHECK_EQ_INT(m_AudioBegins, m_AudioEnds);
    CHECK_EQ_INT(m_SaveBegins, m_SaveEnds);
    Text_ShutdownRam();
    Video_Shutdown();
}

static void M_ResumePause(const bool quit)
{
    m_Event = GAMEPLAY_RUNNING;
    Gameplay_ResumePause(quit);
}

static void M_ResumeGameOver(void)
{
    m_Event = GAMEPLAY_RUNNING;
    Gameplay_ResumeGameOver();
}

static void M_ResumeDialogue(void)
{
    m_Event = GAMEPLAY_RUNNING;
    Gameplay_ResumeDialogue();
}

static GAMEPLAY_EVENTS M_Update(const INPUT_SAMPLE *const sample)
{
    CHECK(Result_Log(Gameplay_Update(sample), LOG_LEVEL_ERROR));
    GAMEPLAY_EVENTS events = { .event = m_Event, .stage = m_Session.stage };
    Gameplay_GetStatistics(&events.statistics);
    return events;
}

static void M_Edge(void)
{
    CHECK(Wait_VSync(&m_Clock));
}

TEST(failed_begin_releases_only_acquired_processes)
{
    M_Init();
    m_Session.program = PROGRAM_OPENING;
    const WAIT_CLOCK before = m_Clock;
    CHECK(!Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    Gameplay_End();
    CHECK_EQ_INT(memcmp(&before, &m_Clock, sizeof(before)), 0);
    CHECK_EQ_INT(m_AudioBegins, 0);
    m_Session.program = PROGRAM_MAIN;
    m_FailScore = true;
    CHECK(!Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    M_Edge();
    const uint16_t count = m_Clock.count2;
    M_End();
    CHECK(!m_Clock.active);
    CHECK_EQ_INT(m_Clock.count2, count);
}

TEST(unsupported_later_demo_context_fails_before_actor_initialization)
{
    M_Init();
    m_Session.demo = 1;
    m_Session.demo_stage = STAGE_EXTRA;
    memset(&m_Assets, 0, sizeof(m_Assets));
    CHECK(!Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    CHECK_EQ_INT(m_Session.stage, STAGE_EXTRA);
    CHECK_EQ_INT(g_Random->seed, 318);
    M_End();
}

TEST(final_stages_own_masks_and_replace_enemy_patterns_before_activation)
{
    for (STAGE target = STAGE_SIX; target <= STAGE_EXTRA; target++) {
        M_Init();
        m_ExpectedSong = target == STAGE_SIX ? "ST05" : "ST06";
        GAMEPLAY_STAGE_ASSETS *const stage = &m_Assets.stages[target];
        *stage = m_Assets.stages[STAGE_ONE];
        stage->patterns = M_Patterns(32, 32, 16);
        memset(&stage->boss, 0, sizeof(stage->boss));
        stage->boss.stage = target;
        if (target == STAGE_EXTRA) {
            stage->boss.backdrop = m_Assets.bombs[0].picture;
            stage->boss.alternate_backdrop = stage->boss.backdrop;
            const SETTINGS settings = m_Session.options;
            Session_Init(&m_Session, &settings);
            Session_BeginExtra(&m_Session, CHARACTER_REIMU, SHOT_A);
        }
        CHECK(Result_Ignore(
            Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
        for (size_t i = 0; target == STAGE_SIX && i < 5; i++) {
            Session_AdvanceStage(&m_Session);
        }
        const INPUT_SAMPLE pause = { .cancel = true };
        GAMEPLAY_EVENTS events = M_Update(&pause);
        for (size_t i = 0; i < 200 && events.event != GAMEPLAY_PAUSE; i++) {
            M_Edge();
            events = M_Update(&pause);
        }
        CHECK_EQ_INT(events.event, GAMEPLAY_PAUSE);
        CHECK_EQ_INT(events.stage, target);
        CHECK_EQ_INT(m_LastScoreRank, target == STAGE_EXTRA ? 4 : 1);
        CHECK_EQ_INT(m_Songs, 1);
        CHECK(Gameplay_GetPatterns()[128].bank == &stage->patterns);
        CHECK_EQ_INT(Gameplay_GetPatterns()[143].image, 15);
        CHECK(Gameplay_GetPatterns()[144].bank == nullptr);
        CHECK_EQ_INT(Boss_GetPhase(), 0);
        Background_SetSpeed(0);
        m_Input.actions = 0;
        M_ResumePause(false);
        const INPUT_SAMPLE released = {};
        for (size_t i = 0; i < 10; i++) {
            M_Edge();
            events = M_Update(&released);
            if (events.event == GAMEPLAY_DIALOGUE_BEFORE_BOSS) {
                break;
            }
        }
        CHECK_EQ_INT(events.event, GAMEPLAY_DIALOGUE_BEFORE_BOSS);
        Gameplay_ClearStagePatterns();
        CHECK(Gameplay_GetPatterns()[127].bank == &m_Assets.small_patterns);
        CHECK(Gameplay_GetPatterns()[128].bank == nullptr);
        const PATTERN_BANK body = {
            .width = 48,
            .height = 96,
            .count = 54,
            .bytes = m_FinalBody,
        };
        const PATTERN_BANK extra = M_Patterns(32, 32, 8);
        CHECK(Result_Ignore(Gameplay_AppendPatterns(&body)));
        CHECK(Result_Ignore(Gameplay_AppendPatterns(&extra)));
        CHECK(Gameplay_GetPatterns()[181].bank == &body);
        CHECK_EQ_INT(Gameplay_GetPatterns()[181].image, 53);
        CHECK(Gameplay_GetPatterns()[182].bank == &extra);
        CHECK_EQ_INT(Gameplay_GetPatterns()[189].image, 7);
        CHECK(Gameplay_GetPatterns()[190].bank == nullptr);
        M_ResumeDialogue();
        for (size_t i = 0; i < 200; i++) {
            M_Edge();
            CHECK_EQ_INT(M_Update(&released).event, GAMEPLAY_RUNNING);
        }
        CHECK_EQ_INT(Boss_GetPhase(), 2);
        CHECK_EQ_INT(
            g_Boss->bombing_background,
            target == STAGE_EXTRA //
                ? BOSS_BACKGROUND_EXTRA
                : BOSS_BACKGROUND_YUUKA6);
        M_End();
    }
}

TEST(
    setup_preserves_elapsed_count_and_hidden_pages_then_pause_quit_finishes_frame)
{
    M_Init();
    for (uint8_t page = 0; page < 2; page++) {
        Video_AccessPage(page);
        Video_WritePixel(VIDEO_VISIBLE_SIZE, 0, 5);
    }
    Video_ScrollUp(123);
    Video_ShowPage(1);
    CHECK(Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    CHECK_EQ_INT(g_Video->scroll, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(m_Session.lives, 3);
    CHECK_EQ_INT(m_Session.bombs, 2);
    for (int row = 0; row < TEXT_ROWS; row++) {
        for (int column = 0; column < TEXT_COLUMNS; column++) {
            CHECK_EQ_INT(g_Text->codes[row][column], ' ');
            CHECK_EQ_INT(
                g_Text->attributes[row][column], TEXT_BLACK | TEXT_REVERSE);
        }
    }
    for (size_t i = 0; i < 5; i++) {
        M_Edge();
    }
    const INPUT_SAMPLE pause = { .cancel = true };
    CHECK_EQ_INT(M_Update(&pause).event, GAMEPLAY_RUNNING);
    CHECK_EQ_INT(m_Clock.count2, 5);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][112 * 640 + 32], 2);
    CHECK_EQ_INT(g_Video->pages[1][112 * 640 + 32], 1);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 5);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 5);
    const RANDOM_STATE random = *g_Random;
    for (size_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(M_Update(&pause).event, GAMEPLAY_RUNNING);
        CHECK_EQ_INT(memcmp(&random, g_Random, sizeof(random)), 0);
        CHECK_EQ_INT(m_Clock.count2, 5);
    }
    GAMEPLAY_EVENTS events = {};
    for (size_t i = 0; i < 200; i++) {
        M_Edge();
        events = M_Update(&pause);
        if (events.event == GAMEPLAY_PAUSE) {
            break;
        }
    }
    CHECK_EQ_INT(events.event, GAMEPLAY_PAUSE);
    CHECK_EQ_INT(m_Songs, 1);
    CHECK_EQ_INT(M_Update(&pause).event, GAMEPLAY_PAUSE);
    const uint16_t count = m_Clock.count2;
    M_ResumePause(true);
    const INPUT_SAMPLE released = {};
    events = M_Update(&released);
    CHECK_EQ_INT(events.event, GAMEPLAY_RETURN_OPENING);
    CHECK_EQ_INT(events.statistics.frames, 1);
    CHECK_EQ_INT(m_Clock.count2, count);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_End();
}

TEST(natural_death_yields_and_continue_resumes_after_player)
{
    M_Init();
    CHECK(Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    const INPUT_SAMPLE pause = { .cancel = true };
    GAMEPLAY_EVENTS events = M_Update(&pause);
    for (size_t i = 0; i < 200 && events.event != GAMEPLAY_PAUSE; i++) {
        M_Edge();
        events = M_Update(&pause);
    }
    CHECK_EQ_INT(events.event, GAMEPLAY_PAUSE);
    m_Input.actions = 0;
    M_ResumePause(false);
    Player_SetInvincibility(0);
    Player_MarkHit();
    Session_SetResources(&m_Session, 1, 0);
    const INPUT_SAMPLE released = {};
    events = M_Update(&released);
    for (size_t i = 0; i < 100 && events.event != GAMEPLAY_GAME_OVER; i++) {
        M_Edge();
        events = M_Update(&released);
    }
    CHECK_EQ_INT(events.event, GAMEPLAY_GAME_OVER);
    CHECK_EQ_INT(m_Session.misses, 1);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    CHECK_EQ_INT(M_Update(&released).event, GAMEPLAY_GAME_OVER);
    Session_SetResources(&m_Session, 3, 2);
    Score_Continue();
    M_ResumeGameOver();
    CHECK_EQ_INT(M_Update(&released).event, GAMEPLAY_RUNNING);
    CHECK_EQ_INT(g_Player->position.y, 368 * 16);
    M_End();
}

TEST(phantom_shots_share_live_background_state_before_a_game_over_yield)
{
    M_Init();
    m_Session.shot = SHOT_B;
    CHECK(Result_Ignore(
        Gameplay_Begin(&m_Assets, &m_Session, &m_Clock, &m_Input)));
    const INPUT_SAMPLE pause = { .cancel = true };
    GAMEPLAY_EVENTS events = M_Update(&pause);
    for (size_t i = 0; i < 200 && events.event != GAMEPLAY_PAUSE; i++) {
        M_Edge();
        events = M_Update(&pause);
    }
    CHECK_EQ_INT(events.event, GAMEPLAY_PAUSE);
    m_Input.actions = 0;
    M_ResumePause(false);
    SHOT_TAIL_VALUES tail = {
        .mask_color = 7,
        .background_state = 17,
        .background_fade = 255,
    };
    for (size_t i = 0; i < ARRAY_SIZE(tail.shapes); i++) {
        tail.shapes[i].position = (MATH16_VECTOR) { 0x1200, 0x2345 };
        tail.shapes[i].angle = 0x56;
        tail.shapes[i].speed = 0x78;
    }
    Background_SetShotTail(&tail);
    const MATH16_VECTOR absent = { -15984, -15984 };
    unsigned fired = 0;
    for (unsigned frame = 0; frame < 500 && fired < 67; frame++) {
        fired += Shots_UpdateFire(
            true, g_Player->position, g_Player->position, absent, &tail);
    }
    CHECK_EQ_INT(fired, 67);
    Background_SetShotTail(&tail);
    Shots_SetPower(128);
    Shots_RefreshLevel();
    const INPUT_SAMPLE shot = { .shot = true };
    for (size_t i = 0; i < 30 && tail.background_state != 8; i++) {
        M_Edge();
        CHECK_EQ_INT(M_Update(&shot).event, GAMEPLAY_RUNNING);
        Background_GetShotTail(&tail);
    }
    CHECK_EQ_INT(tail.mask_color, 218);
    CHECK_EQ_INT(tail.background_state, 8);
    CHECK_EQ_INT(tail.background_fade, 255);
    CHECK_EQ_INT(tail.shapes[0].position.x, 1);
    CHECK_EQ_INT(tail.shapes[11].speed, 0x78);
    tail.background_state = 12;
    tail.background_fade = 17;
    tail.shapes[0].position = (MATH16_VECTOR) { 1234, 3456 };
    Background_SetShotTail(&tail);
    Player_SetInvincibility(0);
    Player_MarkHit();
    Session_SetResources(&m_Session, 1, 0);
    const INPUT_SAMPLE released = {};
    for (size_t i = 0; i < 100 && events.event != GAMEPLAY_GAME_OVER; i++) {
        M_Edge();
        events = M_Update(&released);
    }
    CHECK_EQ_INT(events.event, GAMEPLAY_GAME_OVER);
    Background_GetShotTail(&tail);
    CHECK_EQ_INT(tail.background_state, 12);
    CHECK_EQ_INT(tail.background_fade, 17);
    CHECK_EQ_INT(tail.shapes[0].position.x, 1234);
    CHECK_EQ_INT(tail.shapes[0].position.y, 3456);
    M_End();
}
