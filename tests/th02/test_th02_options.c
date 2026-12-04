#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_init.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/options.h"
#include "th02/scenes/title.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    GAIJI glyphs;
    TRAM_CONSOLE console;
} FIXTURE;

static SESSION *const m_Session = &g_Program.run.session;

// Opens the options as the main menu does, with the cursor on row.
static void M_Init(
    FIXTURE *const f, const int8_t row, const SETTINGS settings,
    const SESSION session)
{
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    TestVSync_Set(0, 0, 0);
    Draw_ChargerInit();
    Text_InitRam();
    memset(f, 0, sizeof(*f));
    memset(&g_Program, 0, sizeof(g_Program));
    Arena_Init(&f->arena, "Options test", 1024 * 1024);
    Video_Init(Arena_Allocator(&f->arena));
    TestVideo_Fill(0, 9);
    TestVideo_Fill(1, 6);
    TestTram_Fill(0x99, 0x99);
    g_Settings = settings;
    *m_Session = session;
    g_Program.assets.title.menu.glyphs = &f->glyphs;
    Text_ConsoleInit(&g_Program.display.console, 0x81);
    g_Program.display.console.cursor_column = 31;
    g_Program.display.console.cursor_row = 7;
    *Title_GetNav() = (MENU_NAV) { .selection = row, .in_option = true };
    TestInit_Begin();
    CHECK(IS_OK(g_SceneOptions.init()));
    CHECK(IS_OK(g_SceneOptions.begin(SCENE_TITLE)));
}

static void M_Free(FIXTURE *const f)
{
    TestInit_End();
    Arena_Free(&f->arena);
}

// Runs one frame after a VSync; returns whether the options popped.
static bool M_Frame(const uint16_t keys)
{
    Wait_VSync();
    static INPUT_SAMPLE sample;
    memset(&sample, 0, sizeof(sample));
    sample.up = (keys & GAME_KEY_UP) != 0;
    sample.down = (keys & GAME_KEY_DOWN) != 0;
    sample.left = (keys & GAME_KEY_LEFT) != 0;
    sample.right = (keys & GAME_KEY_RIGHT) != 0;
    sample.shot = (keys & GAME_KEY_SHOT) != 0;
    sample.cancel = (keys & GAME_KEY_CANCEL) != 0;
    sample.ok = (keys & GAME_KEY_OK) != 0;
    Input_Latch(&sample);
    const int pops = Fake_CallCount("Scene_Pop");
    g_SceneOptions.update();
    return Fake_CallCount("Scene_Pop") != pops;
}

static void M_Select(const int row)
{
    for (int i = 0; i < row; i++) {
        M_Frame(GAME_KEY_DOWN);
        M_Frame(0);
    }
}

static const SETTINGS m_Settings = { 1, 1, 3, 2, false, true };

TEST(option_gate_requires_release_and_does_not_reset_idle)
{
    FIXTURE f;
    M_Init(&f, 0, m_Settings, (SESSION) {});
    const int32_t before = m_Session->frame;
    CHECK(!M_Frame(GAME_KEY_RIGHT));
    CHECK_EQ_INT(g_Settings.difficulty, 1);
    M_Frame(GAME_KEY_CANCEL);
    CHECK(Title_GetNav()->in_option);
    M_Frame(0);
    M_Frame(GAME_KEY_RIGHT | GAME_KEY_LEFT);
    CHECK_EQ_INT(g_Settings.difficulty, 1);
    CHECK_EQ_INT(m_Session->frame, before + 4);
    CHECK_EQ_INT(Title_GetNav()->idle_frame, 4);
    CHECK(!Options_GetSample().input);
    M_Free(&f);
}

TEST(the_first_frame_waits_for_the_menu_frame)
{
    FIXTURE f;
    M_Init(&f, 0, m_Settings, (SESSION) {});
    g_SceneOptions.update();
    CHECK(!Options_GetSample().ready);
    M_Frame(0);
    CHECK(Options_GetSample().ready);
    M_Free(&f);
}

TEST(music_changes_restart_the_music_in_both_directions)
{
    FIXTURE f;
    M_Init(&f, 0, m_Settings, (SESSION) {});
    M_Frame(0);
    M_Select(1);
    M_Frame(GAME_KEY_RIGHT | GAME_KEY_LEFT);
    CHECK_EQ_INT(g_Settings.music, SETTINGS_MUSIC_FM);
    CHECK_EQ_INT(Fake_CallCount("Audio_RestartMusic"), 2);
    CHECK_EQ_INT(Fake_GetReturn("Audio_RestartMusic:on", -1), 1);
    g_Settings.music = SETTINGS_MUSIC_MIDI;
    M_Frame(0);
    M_Frame(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Settings.music, SETTINGS_MUSIC_OFF);
    CHECK_EQ_INT(Fake_CallCount("Audio_RestartMusic"), 3);
    CHECK_EQ_INT(Fake_GetReturn("Audio_RestartMusic:on", -1), 0);
    M_Free(&f);
}

TEST(reset_restores_defaults_and_the_resident_reset_marker)
{
    FIXTURE f;
    M_Init(
        &f, 0, (SETTINGS) { 3, 0, 0, 4, true, false },
        (SESSION) { .score = 1234, .reduce_effects = true, .unused_2 = -7 });
    M_Frame(0);
    M_Select(5);
    M_Frame(GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Settings.difficulty, 1);
    CHECK_EQ_INT(g_Settings.music, 1);
    CHECK_EQ_INT(g_Settings.bombs, 3);
    CHECK_EQ_INT(g_Settings.lives, 2);
    CHECK(!g_Settings.fix_bomb_transition_overread);
    CHECK(!g_Settings.reduce_effects && !m_Session->reduce_effects);
    CHECK_EQ_INT(m_Session->unused_2, 1);
    CHECK_EQ_INT(m_Session->score, 1234);
    CHECK_EQ_INT(Fake_CallCount("Audio_RestartMusic"), 1);
    CHECK_EQ_INT(Fake_GetReturn("Audio_RestartMusic:on", -1), 1);
    M_Free(&f);
}

TEST(cancel_pops_after_the_frame_with_the_cursor_on_option)
{
    FIXTURE f;
    M_Init(&f, 0, m_Settings, (SESSION) {});
    const int32_t before = m_Session->frame;
    CHECK(!M_Frame(0));
    CHECK(M_Frame(GAME_KEY_CANCEL));
    CHECK(!Title_GetNav()->in_option && !Options_GetSample().ready);
    CHECK_EQ_INT(Title_GetNav()->selection, 3);
    CHECK_EQ_INT(m_Session->frame, before + 2);
    M_Free(&f);
}

TEST(options_clear_uses_the_shared_console_cursor_and_live_attribute)
{
    FIXTURE f;
    M_Init(&f, 0, m_Settings, (SESSION) {});
    Text_ConsoleInit(&f.console, 0x81);
    f.console.cursor_column = 31;
    f.console.cursor_row = 7;
    f.console.cursor_visible = f.console.system_line_visible = false;
    Menu_Clear(&f.console, 5);
    CHECK_EQ_INT(f.console.cursor_column, 0);
    CHECK_EQ_INT(f.console.cursor_row, 0);
    CHECK_EQ_INT(TestTram_Attribute(0), 0x81);
    CHECK_EQ_INT(TestTram_Attribute(2000), 0x99);
    CHECK_EQ_INT(g_Video->pages[0][0], 9);
    CHECK(!f.console.cursor_visible && !f.console.system_line_visible);
    M_Free(&f);
}

TEST(option_values_restore_the_source_width_and_select_page_zero)
{
    FIXTURE f;
    M_Init(&f, 2, m_Settings, (SESSION) {});
    f.glyphs.rows[0xa3][0] = 0x8000;
    Video_AccessPage(1);
    Video_ShowPage(1);
    CHECK(!M_Frame(0));
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(TestTram_Code(18 * 80 + 49), 0x2357);
    CHECK_EQ_INT(TestTram_Attribute(18 * 80 + 49), TRAM_WHITE);
    CHECK_EQ_INT(TestTram_Attribute(19 * 80 + 49), TRAM_YELLOW);
    TestVideo_Fill(1, 3);
    M_Frame(GAME_KEY_DOWN);
    CHECK_EQ_INT(TestTram_Attribute(18 * 80 + 49), TRAM_YELLOW);
    CHECK_EQ_INT(TestTram_Attribute(19 * 80 + 49), TRAM_WHITE);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const bool restored =
            i / 640 >= 292 && i / 640 < 324 && i % 640 >= 392 && i % 640 < 424;
        CHECK_EQ_INT(
            g_Video->pages[0][i],
            i == 292 * 640 + 396 || i == 308 * 640 + 396 ? 0
                : restored                               ? 3
                : i < VIDEO_VISIBLE_SIZE                 ? 6
                                                         : 9);
        CHECK_EQ_INT(g_Video->pages[1][i], 3);
    }
    M_Free(&f);
}

TEST(option_rank_and_music_keep_source_alignment_and_swapped_font_slots)
{
    FIXTURE f;
    M_Init(&f, 1, m_Settings, (SESSION) {});
    g_Settings.music = SETTINGS_MUSIC_MIDI;
    M_Frame(0);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 42), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 44), 0x3657);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 50), 0x3757);
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 50), TRAM_YELLOW);
    CHECK_EQ_INT(TestTram_Code(17 * 80 + 24), 0x3757);
    CHECK_EQ_INT(TestTram_Code(17 * 80 + 47), 0x3757);
    CHECK_EQ_INT(TestTram_Code(17 * 80 + 53), 0x3257);
    CHECK_EQ_INT(TestTram_Attribute(17 * 80 + 54), TRAM_WHITE);
    M_Free(&f);
}

TEST(option_commands_preserve_charger_and_init_keeps_hidden_tails)
{
    FIXTURE f;
    M_Init(&f, 5, m_Settings, (SESSION) {});
    Draw_ChargerSetColor(7);
    Draw_ChargerSetPlanes(1);
    M_Frame(0);
    CHECK_EQ_INT(TestTram_Code(21 * 80 + 35), 0x3b57);
    CHECK_EQ_INT(TestTram_Attribute(21 * 80 + 35), TRAM_WHITE);
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 36), 0x3a57);
    CHECK_EQ_INT(TestTram_Attribute(23 * 80 + 36), TRAM_YELLOW);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], i < VIDEO_VISIBLE_SIZE ? 6 : 9);
        CHECK_EQ_INT(g_Video->pages[1][i], 6);
    }
    CHECK_EQ_INT(TestTram_Code(0), ' ');
    CHECK_EQ_INT(TestTram_Attribute(0), 0x81);
    static TEST_TRAM tram;
    TestTram_Read(&tram);
    for (size_t i = 2000; i < TRAM_PLANE_CELLS; i++) {
        CHECK_EQ_INT(tram.cells[i].code, 0x99);
        CHECK_EQ_INT(tram.cells[i].attribute, 0x99);
    }
    M_Free(&f);
}
