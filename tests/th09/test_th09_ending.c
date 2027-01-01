#include "tests/gfx_recorder.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/anm.h"
#include "th09/data.h"
#include "th09/gui/msg.h"
#include "th09/progress.h"
#include "th09/saves.h"
#include "th09/scene.h"
#include "th09/scenes/ending.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/memory.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_STAFF_SPRITES 4
#define M_TEXT_SCRIPTS 0x20

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Skip = { .skip = true };
static char m_Music[64];
static float m_Fade;

static ENDING_SCRIPT M_Script(const char *const text, const size_t size)
{
    ENDING_SCRIPT script;
    Ending_LoadScript(text, size, &script);
    return script;
}

TEST(a_text_line_converts_from_cp932_as_a_whole)
{
    const char text[] = "\x89\xd4\x89\x66\r\n"; // 花映
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 0), "花映");
    Ending_FreeScript(&script);
}

TEST(a_command_line_has_no_text)
{
    const char text[] = "@c255\0\r\nAB\r\n";
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK(Ending_GetScriptLine(&script, 0) == nullptr);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 8), "AB");
    Ending_FreeScript(&script);
}

TEST(a_line_cut_by_the_end_of_the_data_still_converts)
{
    const char text[] = "AB";
    ENDING_SCRIPT script = M_Script(text, sizeof(text) - 1);
    CHECK_EQ_STR(Ending_GetScriptLine(&script, 0), "AB");
    Ending_FreeScript(&script);
}

// Writes name with count scripts, each of which waits, after it shows
// its sprite when shows holds.
static void M_WriteAnm(
    const char *const name, const int32_t count, const bool shows)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 32, 16, "@");
    for (int32_t i = 0; i < count; i++) {
        AnmBuilder_AddSprite(anm, i, 0.0f, 0.0f, 16.0f, 16.0f);
    }
    for (int32_t i = 0; i < count; i++) {
        const uint32_t sprite = (uint32_t)i;
        const int32_t s = AnmBuilder_BeginScript(anm, i);
        if (shows) {
            AnmBuilder_Instr(anm, s, 3, 0, 0, &sprite, 1);
        }
        AnmBuilder_Instr(anm, s, 20, 10000, 0, nullptr, 0);
        AnmBuilder_End(anm, s);
    }
    size_t size = 0;
    uint8_t *const bytes = AnmBuilder_Build(&builder, &size);
    MenuSetup_WriteFile(name, bytes, size);
    MenuSetup_Remount();
    Allocator_Free(&g_HeapAllocator, bytes, size);
}

static void M_WriteScript(
    const char *const name, const char *const text, const size_t size)
{
    MenuSetup_WriteFile(name, text, size);
    MenuSetup_Remount();
}

#define M_SCRIPT(name_, text_) M_WriteScript(name_, text_, sizeof(text_) - 1)

// Writes each character's ending as a script that plays the piece with
// the character's index as its id and ends.
static void M_WriteEndings(void)
{
    for (int32_t i = 0; i < ENDING_COUNT; i++) {
        const char text[] = { '@', 'm', (char)i, '\r', '\n', '@', 'z' };
        M_WriteScript(g_EndingPaths[i], text, sizeof(text));
    }
}

// Sets the run that reaches the ending: P1 plays character in mode on
// Normal.
static void M_SetRun(const SESSION_MODE mode, const int32_t character)
{
    Session_Reset();
    Session_SetMode(mode);
    Session_SetCharacter(SIDE_P1, character);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
}

// Starts the menus' setup with text sprites that show nothing until a
// line renders, and the staff sprites.
static void M_Setup(const char *const case_name)
{
    MenuSetup_Start(case_name);
    M_WriteAnm("text.anm", M_TEXT_SCRIPTS, false);
    M_WriteAnm("staff01.anm", M_STAFF_SPRITES, true);
    const RESULT text = Anm_Load(ANM_SLOT_TEXT, "text.anm", 0x700);
    CHECK(Result_Log(text, LOG_LEVEL_ERROR));
    M_WriteEndings();
    m_Music[0] = '\0';
    m_Fade = 0.0f;
    M_SetRun(SESSION_MODE_STORY, CHARACTER_REIMU);
}

static void M_Tick(const BUTTONS_SAMPLE input)
{
    MenuSetup_Tick(input);
    if (g_SoundEvents->music == SOUND_MUSIC_PLAY) {
        memcpy(m_Music, g_SoundEvents->music_path, sizeof(m_Music) - 1);
    }
    if (g_SoundEvents->fade == SOUND_FADE_OUT) {
        m_Fade = g_SoundEvents->fade_seconds;
    }
}

// Begins the ending in a tick that also runs its first calc.
static void M_BeginEnding(void)
{
    SceneTest_StartAt(&g_SceneFlow, SCENE_ENDING);
    M_Tick(g_MenuNoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_ENDING);
}

// Returns the number of ticks with input until the title runs after the
// ending.
static int32_t M_TicksToEnd(const BUTTONS_SAMPLE input, const int32_t limit)
{
    for (int32_t i = 1; i <= limit; i++) {
        M_Tick(input);
        if (SceneTest_Bottom() == SCENE_TITLE) {
            return i;
        }
    }
    return -1;
}

static void M_Run(const char *const text, const size_t size)
{
    M_WriteScript(g_EndingPaths[CHARACTER_REIMU], text, size);
}

#define M_RUN(text_) M_Run(text_, sizeof(text_) - 1)

// Starts the white fade through the final dialogue's instruction.
static void M_StartDialogueFade(void)
{
    static const uint8_t bytes[] = {
        0,
        0,
        GUI_MSG_OP_FADE_OUT_SCREEN,
        0,
        0,
        0,
        GUI_MSG_OP_HALT,
        0,
        0,
        0,
        GUI_MSG_OP_END,
        0,
    };
    const TH09_DATA_MSG_SCRIPT scripts[] = {
        { .bytes = bytes, .size = sizeof(bytes), .weight = 0x80 },
    };
    MenuSetup_WriteMsg("pl00.msg", scripts, 1);
    MenuSetup_Remount();
    CHECK(Result_Log(Gui_LoadMsg(), LOG_LEVEL_ERROR));
    Gui_StartMsg(SIDE_P1, 0);
    CHECK_EQ_INT(Gui_RunMsg(), GUI_NEXT_NONE);
    Gui_FreeMsg();
}

static int32_t M_ScreenFades(const uint32_t color)
{
    int32_t count = 0;
    for (int32_t i = 0; i < GfxRecorder_QuadCount(); i++) {
        const GFX_RECORDED_QUAD *const quad = GfxRecorder_Quad(i);
        const GFX_VERTEX *const vertices = quad->vertices;
        if (quad->texture == nullptr && vertices[0].position.x == 0.0f
            && vertices[0].position.y == 0.0f
            && vertices[2].position.x == 640.0f
            && vertices[2].position.y == 480.0f
            && vertices[0].color.red == ((color >> 16) & 0xff)
            && vertices[0].color.green == ((color >> 8) & 0xff)
            && vertices[0].color.blue == (color & 0xff)) {
            count++;
        }
    }
    return count;
}

TEST(the_ending_finishes_only_the_dialogues_white_fade)
{
    M_Setup("dialogue_fade_ending");
    M_RUN(
        "@r600\0"
        "600\0\r\n@z\r\n");
    M_StartDialogueFade();
    ScreenEffect_FadeOutScreen(1000, 0x123456);
    ScreenEffect_Shake(SIDE_P1, 1000, 4, 0);
    M_BeginEnding();
    MenuSetup_Run(12);
    CHECK_EQ_INT(M_ScreenFades(0xffffff), 0);
    CHECK_EQ_INT(M_ScreenFades(0x123456), 1);
    const uint16_t seed = g_Random->seed;
    M_Tick(g_MenuNoInput);
    CHECK(g_Random->seed != seed);
    MenuSetup_Stop();
}

TEST(the_title_finishes_only_the_dialogues_white_fade)
{
    M_Setup("dialogue_fade_title");
    M_StartDialogueFade();
    ScreenEffect_FadeOutScreen(1000, 0x123456);
    ScreenEffect_Shake(SIDE_P1, 1000, 4, 0);
    MenuSetup_Run(12);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    // The title's own fade-in remains; the dialogue's fade has ended.
    CHECK_EQ_INT(M_ScreenFades(0xffffff), 1);
    CHECK_EQ_INT(M_ScreenFades(0x123456), 1);
    const uint16_t seed = g_Random->seed;
    M_Tick(g_MenuNoInput);
    CHECK(g_Random->seed != seed);
    MenuSetup_Stop();
}

TEST(p1s_character_picks_the_ending)
{
    M_Setup("pick");
    M_SetRun(SESSION_MODE_STORY, CHARACTER_MEDICINE);
    M_BeginEnding();
    CHECK_EQ_STR(m_Music, "th09_13.wav");
    CHECK_EQ_INT(M_TicksToEnd(g_MenuNoInput, 5), 1);
    MenuSetup_Stop();
}

TEST(a_story_clear_counts_for_p1s_character_and_difficulty)
{
    M_Setup("clear");
    M_SetRun(SESSION_MODE_STORY, CHARACTER_CIRNO);
    M_BeginEnding();
    CHECK_EQ_INT(Progress_GetClears(CHARACTER_CIRNO, DIFFICULTY_NORMAL), 1);
    CHECK_EQ_INT(Progress_GetClears(CHARACTER_CIRNO, DIFFICULTY_EASY), 0);
    MenuSetup_Stop();
}

TEST(a_match_counts_no_clear)
{
    M_Setup("match");
    M_SetRun(SESSION_MODE_MATCH, CHARACTER_CIRNO);
    M_BeginEnding();
    CHECK(!Progress_HasCleared(CHARACTER_CIRNO));
    MenuSetup_Stop();
}

// Ends the scenes, as a quit does, and starts the chain again.
static void M_Restart(void)
{
    Chain_Shutdown();
    Chain_Init();
    CHECK(Result_Log(Scene_Register(), LOG_LEVEL_ERROR));
}

// Plays the story endings of the characters from CHARACTER_REIMU to last.
static void M_ClearUpTo(const int32_t last)
{
    for (int32_t character = CHARACTER_REIMU; character <= last; character++) {
        M_Restart();
        M_SetRun(SESSION_MODE_STORY, character);
        M_BeginEnding();
        M_TicksToEnd(g_MenuNoInput, 5);
    }
}

TEST(two_clears_open_the_met_cirno_and_mystia)
{
    M_Setup("unlock");
    Progress_CountMatchMet(CHARACTER_CIRNO);
    M_ClearUpTo(CHARACTER_REIMU);
    CHECK(g_Progress->play_stats.story_open[CHARACTER_CIRNO] == 0);
    M_ClearUpTo(CHARACTER_MARISA);
    CHECK(g_Progress->play_stats.story_open[CHARACTER_CIRNO] != 0);
    CHECK(g_Progress->play_stats.story_open[CHARACTER_MYSTIA] == 0);
    MenuSetup_Stop();
}

TEST(clearing_eiki_opens_everyone)
{
    M_Setup("everyone");
    M_ClearUpTo(CHARACTER_EIKI);
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    for (int32_t i = CHARACTER_REIMU; i <= CHARACTER_EIKI; i++) {
        CHECK(stats->story_open[i] != 0);
        CHECK(stats->extra_open[i] != 0);
    }
    CHECK(stats->versus_open[CHARACTER_MERLIN] != 0);
    CHECK(stats->versus_open[CHARACTER_LUNASA] != 0);
    MenuSetup_Stop();
}

TEST(skip_runs_up_to_nine_times_a_calc_without_a_clear)
{
    M_Setup("nine");
    M_RUN(
        "@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@w1\0"
        "1\0\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(m_Skip, 20), 4);
    MenuSetup_Stop();
}

TEST(the_minimum_frames_hold_a_wait_against_confirm)
{
    M_Setup("minimum");
    M_RUN(
        "@w10\0"
        "3\0\r\n@z\r\n");
    M_BeginEnding();
    M_Tick(m_Shoot);
    M_Tick(g_MenuNoInput);
    CHECK(SceneTest_Bottom() != SCENE_TITLE);
    M_Tick(g_MenuNoInput);
    M_Tick(m_Shoot);
    M_Tick(g_MenuNoInput);
    CHECK(SceneTest_Bottom() != SCENE_TITLE);
    M_Tick(g_MenuNoInput);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    MenuSetup_Stop();
}

TEST(a_text_line_waits_the_line_delay)
{
    M_Setup("text");
    M_RUN("Hello, world.\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(g_MenuNoInput, 20), 10);
    MenuSetup_Stop();
}

TEST(music_fades_over_its_seconds)
{
    M_Setup("fade_music");
    M_RUN("@M3\0\r\n@z\r\n");
    M_BeginEnding();
    M_TicksToEnd(g_MenuNoInput, 5);
    CHECK(m_Fade == 3.0f);
    MenuSetup_Stop();
}

TEST(the_staff_roll_loads_its_sprites_and_shows_a_picture)
{
    M_Setup("staff");
    M_SCRIPT(
        "endstaff.end",
        "@R\r\n@a0\0"
        "1\0"
        "1\0\r\n@r100\0"
        "100\0\r\n");
    M_RUN("@Fendstaff.end\0\r\n");
    M_BeginEnding();
    M_Tick(g_MenuNoInput);
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    MenuSetup_Stop();
}

TEST(a_fade_out_steps_with_the_script_over_half_its_frames)
{
    M_Setup("fade");
    M_RUN(
        "@1"
        "4\0\r\n@r100\0"
        "100\0\r\n");
    M_BeginEnding();
    uint8_t alphas[4] = {};
    for (int32_t i = 0; i < 4; i++) {
        M_Tick(g_MenuNoInput);
        const int32_t count = GfxRecorder_QuadCount();
        alphas[i] = count > 0
            ? GfxRecorder_Quad(count - 1)->vertices[0].color.alpha
            : 0;
    }
    CHECK_EQ_INT(alphas[0], 0);
    CHECK_EQ_INT(alphas[1], 127);
    CHECK_EQ_INT(alphas[2], 255);
    CHECK_EQ_INT(alphas[3], 255);
    MenuSetup_Stop();
}

TEST(a_script_without_its_end_command_ends_at_its_last_byte)
{
    M_Setup("no_end");
    M_RUN("@c255\0\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(g_MenuNoInput, 5), 1);
    MenuSetup_Stop();
}

TEST(an_unknown_command_letter_is_skipped)
{
    M_Setup("unknown");
    M_RUN("@q123\0\r\n@z\r\n");
    M_BeginEnding();
    CHECK_EQ_INT(M_TicksToEnd(g_MenuNoInput, 5), 1);
    MenuSetup_Stop();
}
