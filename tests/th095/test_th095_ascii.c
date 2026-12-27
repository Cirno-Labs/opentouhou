#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/game_time.h"
#include "th095/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

// Writes an ascii.anm with a 9 by 14 glyph for each character from ' ' to
// '~', and an empty capture.anm, and adds the elements.
static void M_Setup(const char *const case_name)
{
    ANM_BUILDER ascii;
    AnmBuilder_Init(&ascii);
    ANM_BUILDER_ANM *const glyphs = AnmBuilder_Add(&ascii, 256, 256, "@");
    for (int32_t i = 0; i < 95; i++) {
        const float x = (float)(i % 16 * 16);
        const float y = (float)(i / 16 * 16);
        AnmBuilder_AddSprite(glyphs, i, x, y, 9.0f, 14.0f);
    }
    ANM_BUILDER capture;
    AnmBuilder_Init(&capture);
    ANM_BUILDER_ANM *const frame = AnmBuilder_Add(&capture, 64, 64, "@");
    AnmBuilder_AddSprite(frame, 0, 0.0f, 0.0f, 64.0f, 64.0f);
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&ascii, m_Directory, "ascii.anm");
    AnmBuilder_WriteFile(&capture, m_Directory, "capture.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(Render_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Render_BeginDraw();
    Chain_RunDraw();
    Gfx_EndTick();
}

TEST(strings_draw_a_glyph_per_character_after_the_frame_rate)
{
    M_Setup("strings");
    Ascii_SetFrameRate(60.0f);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    Ascii_SetColor(COLOR_ARGB(0x80, 0x10, 0x20, 0x30));
    Ascii_AddString((VEC3) { 10.0f, 20.0f, 0.0f }, "A B\nC");
    Ascii_SetColor(COLOR_WHITE);
    M_Draw();
    // A, B, C, then "60.0fps".
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 10);
    const GFX_RECORDED_QUAD *const a = GfxRecorder_Quad(0);
    CHECK(a->vertices[0].position.x == 9.5f);
    CHECK(a->vertices[0].position.y == 19.5f);
    CHECK_EQ_INT(a->vertices[0].color.alpha, 0x80);
    CHECK(GfxRecorder_Quad(1)->vertices[0].position.x == 27.5f);
    CHECK(GfxRecorder_Quad(2)->vertices[0].position.x == 9.5f);
    CHECK(GfxRecorder_Quad(2)->vertices[0].position.y == 33.5f);
    const GFX_RECORDED_QUAD *const six = GfxRecorder_Quad(3);
    CHECK(six->vertices[0].position.x == 287.5f);
    CHECK(six->vertices[0].position.y == -0.5f);
    CHECK_EQ_INT(six->vertices[0].color.blue, 0xff);
    M_Teardown();
}

TEST(the_calc_counts_nothing_while_a_photo_is_captured)
{
    M_Setup("capturing");
    Anm_SetPhotoCapturing(true);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->update_count, 0);
    Anm_SetPhotoCapturing(false);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    M_Teardown();
}

TEST(the_late_queue_draws_nothing_while_hidden)
{
    M_Setup("late_hidden");
    Ascii_AddLateFormat((VEC3) { 0.0f, 0.0f, 0.0f }, "%d", 42);
    Ascii_HideLateStrings(true);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    Ascii_HideLateStrings(false);
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 2);
    M_Teardown();
}

TEST(the_frame_rate_shows_only_once_set)
{
    M_Setup("unset");
    Ascii_AddString((VEC3) { 0.0f, 0.0f, 0.0f }, "A");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    M_Teardown();
}

TEST(a_low_frame_rate_shows_in_blue_and_the_calc_empties_the_queues)
{
    M_Setup("slow");
    Ascii_SetFrameRate(19.6f);
    Ascii_AddLateString((VEC3) { 0.0f, 0.0f, 0.0f }, "X");
    Chain_RunCalc();
    M_Draw();
    // "19.6fps" alone.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 7);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.red, 0x50);
    CHECK_EQ_INT(GfxRecorder_Quad(0)->vertices[0].color.blue, 0xff);
    M_Teardown();
}
