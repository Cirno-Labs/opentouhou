#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/scenes/dialogue.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

static BFNT_PATTERN_IMAGE m_Patterns[256];
static DIALOGUE_ASSETS m_Assets;
static unsigned m_Resumes;
static uint64_t m_Time;
static BOSS_SURVIVOR m_Survivor;
static char m_Song[13];

void Gameplay_ResumeDialogue(void)
{
    m_Resumes++;
}

RESULT Gameplay_ClearStagePatterns(void)
{
    return OK;
}

RESULT Gameplay_AppendBossPatterns([[maybe_unused]] const uint8_t bank)
{
    return OK;
}

BOSS_SURVIVOR Gameplay_GetSurvivor(void)
{
    return m_Survivor;
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    return m_Patterns;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    snprintf(m_Song, sizeof(m_Song), "%s", name);
    *out = MUSIC_ST00;
    return OK;
}

void Audio_LoadSong(const MUSIC_ID song)
{
}

void Audio_StartSong(void)
{
}

void Audio_StopSong(void)
{
}

// A box with one character, a key wait, a second character and the stop.
static const DIALOGUE_COMMAND m_Commands[] = {
    { .command = { .kind = DIALOGUE_BOX } },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'a', .advance = 8 },
    },
    { .command = { .kind = DIALOGUE_KEY } },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'b', .advance = 8 },
    },
    { .command = { .kind = DIALOGUE_STOP } },
};

static void M_Init(void)
{
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.scripts[0][0] = (DIALOGUE_SCRIPT) {
        .commands = m_Commands,
        .count = (int32_t)ARRAY_SIZE(m_Commands),
    };
    fake_Assets.dialogue = m_Assets;
    m_Resumes = 0;
    m_Time = 0;
    m_Survivor = BOSS_SURVIVOR_NONE;
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Wait_BeginApplication();
    Wait_BeginProgram();
    Palette_Bind(Video_SetDac);
    Input_Clear();
    TestSession_Edit()->character = 0;
    TestSession_Edit()->stage = 0;
    fake_Scene = (FAKE_SCENE) { .top = SCENE_DIALOGUE };
    Dialogue_Begin(&fake_Assets.dialogue);
}

static void M_Free(void)
{
    Dialogue_End();
    Text_ShutdownRam();
    Video_Shutdown();
}

static INPUT_SAMPLE M_Sample(const bool shot)
{
    m_Time += 16667;
    return (INPUT_SAMPLE) { .shot = shot, .frame_microseconds = m_Time };
}

// Runs one host frame: an update before its VSync, the VSync if it has
// one and an update after it. Returns the actions seen before the VSync.
static uint16_t M_Frame(const bool shot, const bool vsync)
{
    const INPUT_SAMPLE sample = M_Sample(shot);
    Input_Store(&sample);
    g_SceneDialogue.update();
    const uint16_t before = g_Input->actions;
    if (vsync) {
        Wait_VSync();
        g_SceneDialogue.update();
    }
    CHECK(fake_Scene.event != SCENE_EVENT_SHUTDOWN);
    return before;
}

// Begins with shot held, which spills the box's text up to its key wait.
static void M_ReachKeyWait(void)
{
    const INPUT_SAMPLE sample = M_Sample(true);
    Input_Store(&sample);
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_GAMEPLAY)));
    for (int frame = 0; frame < 60; frame++) {
        M_Frame(true, true);
    }
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
}

static void M_Finish(void)
{
    for (int frame = 0; frame < 20 && fake_Scene.notifies == 0; frame++) {
        M_Frame(false, true);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK_EQ_INT(m_Resumes, 1);
}

TEST(key_wait_sees_a_release_only_after_its_frames_vsync)
{
    M_Init();
    M_ReachKeyWait();
    CHECK_EQ_INT(M_Frame(false, true), GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(M_Frame(true, true), 0);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}

TEST(key_wait_sees_a_release_in_a_frame_without_vsync_one_frame_later)
{
    M_Init();
    M_ReachKeyWait();
    CHECK_EQ_INT(M_Frame(false, false), GAME_KEY_SHOT);
    CHECK_EQ_INT(M_Frame(false, true), 0);
    CHECK_EQ_INT(M_Frame(false, true), 0);
    CHECK_EQ_INT(M_Frame(true, true), 0);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}

TEST(key_wait_ignores_a_press_until_the_next_vsync)
{
    M_Init();
    M_ReachKeyWait();
    M_Frame(false, true);
    CHECK_EQ_INT(M_Frame(true, false), 0);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    M_Frame(true, true);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}

// Every stage's script and both survivors' per character, each naming its
// character, its route (the stage, 7 for Mai and 8 for Yuki) and its half
// in a song command before each stop.
static DIALOGUE_COMMAND m_Routes[CHARACTER_COUNT][STAGE_EXTRA + 3][4];

static void M_InitRoutes(void)
{
    M_Init();
    DIALOGUE_ASSETS *const assets = &fake_Assets.dialogue;
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t route = 0; route < STAGE_EXTRA + 3; route++) {
            DIALOGUE_COMMAND *const commands = m_Routes[character][route];
            for (size_t half = 0; half < 2; half++) {
                SCRIPT_COMMAND *const music = &commands[half * 2].command;
                music->kind = DIALOGUE_MUSIC;
                snprintf(
                    music->name, sizeof(music->name), "%zu%zu%c", character,
                    route, (char)('a' + half));
                commands[half * 2 + 1].command.kind = DIALOGUE_STOP;
            }
            const DIALOGUE_SCRIPT script = { .commands = commands, .count = 4 };
            if (route <= STAGE_EXTRA) {
                assets->scripts[character][route] = script;
            } else {
                assets->survivors[character][route - STAGE_EXTRA - 1] = script;
            }
        }
    }
}

// Runs one dialogue call and returns the song command it went through.
static const char *M_Talk(
    const CHARACTER character, const STAGE stage, const BOSS_SURVIVOR survivor)
{
    TestSession_Edit()->character = character;
    TestSession_Edit()->stage = stage;
    m_Survivor = survivor;
    m_Song[0] = '\0';
    m_Resumes = 0;
    fake_Scene = (FAKE_SCENE) { .top = SCENE_DIALOGUE };
    const INPUT_SAMPLE sample = M_Sample(false);
    Input_Store(&sample);
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_GAMEPLAY)));
    for (int frame = 0; frame < 60 && m_Resumes == 0; frame++) {
        M_Frame(false, true);
    }
    CHECK_EQ_INT(m_Resumes, 1);
    return m_Song;
}

TEST(each_character_and_stage_talks_before_and_after_the_boss)
{
    M_InitRoutes();
    for (CHARACTER character = 0; character < CHARACTER_COUNT; character++) {
        for (STAGE stage = STAGE_ONE; stage <= STAGE_EXTRA; stage++) {
            char half[4] = {};
            for (char name = 'a'; name <= 'b'; name++) {
                snprintf(half, sizeof(half), "%d%d%c", character, stage, name);
                CHECK_EQ_STR(
                    M_Talk(character, stage, BOSS_SURVIVOR_NONE), half);
            }
        }
    }
    M_Free();
}

TEST(stage_4_survivor_talks_from_her_own_script)
{
    static const struct {
        BOSS_SURVIVOR survivor;
        const char *before;
        const char *after;
    } survivors[] = {
        { BOSS_SURVIVOR_MAI, "27a", "27b" },
        { BOSS_SURVIVOR_YUKI, "28a", "28b" },
    };
    for (size_t i = 0; i < ARRAY_SIZE(survivors); i++) {
        M_InitRoutes();
        const BOSS_SURVIVOR survivor = survivors[i].survivor;
        CHECK_EQ_STR(
            M_Talk(CHARACTER_MIMA, STAGE_FOUR, BOSS_SURVIVOR_NONE), "23a");
        CHECK_EQ_STR(
            M_Talk(CHARACTER_MIMA, STAGE_FOUR, survivor), survivors[i].before);
        CHECK_EQ_STR(
            M_Talk(CHARACTER_MIMA, STAGE_FOUR, survivor), survivors[i].after);
        M_Free();
    }
}

TEST(a_new_stage_starts_its_script_from_the_top)
{
    M_InitRoutes();
    CHECK_EQ_STR(M_Talk(CHARACTER_YUUKA, STAGE_ONE, BOSS_SURVIVOR_NONE), "30a");
    CHECK_EQ_STR(M_Talk(CHARACTER_YUUKA, STAGE_TWO, BOSS_SURVIVOR_NONE), "31a");
    M_Free();
}

// A box with a letter, a kanji, a second letter and a key wait.
static const DIALOGUE_COMMAND m_Advances[] = {
    { .command = { .kind = DIALOGUE_BOX } },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'a', .advance = 8 },
    },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 0x2422, .advance = 16 },
    },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'b', .advance = 8 },
    },
    { .command = { .kind = DIALOGUE_KEY } },
    { .command = { .kind = DIALOGUE_STOP } },
};

TEST(text_moves_one_column_past_halfwidth_glyphs_and_two_past_others)
{
    M_Init();
    fake_Assets.dialogue.scripts[0][0] = (DIALOGUE_SCRIPT) {
        .commands = m_Advances,
        .count = (int32_t)ARRAY_SIZE(m_Advances),
    };
    M_ReachKeyWait();
    CHECK_EQ_INT(g_Text->codes[20][20], 'a');
    CHECK_EQ_INT(g_Text->codes[20][23], 'b');
    M_Free();
}
