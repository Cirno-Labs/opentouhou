#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/game_time.h"
#include "th10/render.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "stg/chain.h"

#include <string.h>

#define M_TEXTURE_WIDTH 1024
#define M_LOADING_SCRIPT 6

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static char *m_Directory;

// The loading sprite's script ends at its interrupt 1 label.
static const uint32_t m_EndLabel[1] = { 1 };

// Writes ascii.anm, whose sprite i is 8 by 8 pixels at u i / 1024, and
// whose scripts 0 to 6 show sprite 0, script 6 until its interrupt 1
// deletes it; and text.anm and capture.anm, with one sprite each.
static void M_WriteFiles(void)
{
    ANM_BUILDER ascii;
    AnmBuilder_Init(&ascii);
    ANM_BUILDER_ANM *const anm =
        AnmBuilder_Add(&ascii, M_TEXTURE_WIDTH, 16, "@");
    for (int32_t i = 0; i < 2 * ASCII_FONT_GLYPHS; i++) {
        AnmBuilder_AddSprite(anm, i, (float)i, 0.0f, 8.0f, 8.0f);
    }
    const uint32_t args[1] = { 0 };
    for (int32_t i = 0; i <= M_LOADING_SCRIPT; i++) {
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 3, 0, 0, args, 1);
        AnmBuilder_Instr(anm, script, 63, 0, 0, args, 0);
        if (i == M_LOADING_SCRIPT) {
            AnmBuilder_Instr(anm, script, 64, 0, 0, m_EndLabel, 1);
            AnmBuilder_Instr(anm, script, 1, 0, 0, args, 0);
        }
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(&ascii, m_Directory, "ascii.anm");
    ANM_BUILDER other;
    AnmBuilder_Init(&other);
    ANM_BUILDER_ANM *const one = AnmBuilder_Add(&other, 256, 256, "@");
    AnmBuilder_AddSprite(one, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    AnmBuilder_WriteFile(&other, m_Directory, "text.anm");
    AnmBuilder_WriteFile(&other, m_Directory, "capture.anm");
}

static void M_Setup(const char *const case_name, const bool active)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    M_WriteFiles();
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(Ascii_Register(), LOG_LEVEL_ERROR));
    if (active) {
        Ascii_Activate();
    }
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static void M_Draw(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

static int32_t M_Sprite(const int32_t quad)
{
    const float u = GfxRecorder_Quad(quad)->vertices[0].uv.x;
    return (int32_t)(u * (float)M_TEXTURE_WIDTH + 0.5f);
}

static float M_X(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.x;
}

static float M_Y(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->vertices[0].position.y;
}

static float M_Width(const int32_t quad)
{
    const GFX_RECORDED_QUAD *const q = GfxRecorder_Quad(quad);
    return q->vertices[1].position.x - q->vertices[0].position.x;
}

static uint32_t M_Color(const int32_t quad)
{
    const GFX_COLOR c = GfxRecorder_Quad(quad)->vertices[0].color;
    return (uint32_t)c.alpha << 24 | (uint32_t)c.red << 16
        | (uint32_t)c.green << 8 | c.blue;
}

static float M_ScissorX(const int32_t quad)
{
    return GfxRecorder_Quad(quad)->view.scissor_x;
}

TEST(register_loads_the_files_and_runs_nothing_until_activated)
{
    M_Setup("register", false);
    CHECK(Anm_GetFile(ASCII_SLOT) != nullptr);
    CHECK(Anm_GetFile(ASCII_CAPTURE_SLOT) != nullptr);
    CHECK(Anm_GetFile(0) != nullptr);
    CHECK_EQ_INT(g_AsciiText->glyph_advance, 9);
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "A");
    Chain_RunCalc();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 0);
    CHECK_EQ_INT(g_AsciiText->string_count, 1);
    CHECK_EQ_INT(g_AsciiText->update_count, 0);
    Ascii_Activate();
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_AsciiText->string_count, 0);
    CHECK_EQ_INT(g_AsciiText->update_count, 1);
    M_Teardown();
}

TEST(strings_advance_by_the_glyph_advance_and_scale)
{
    M_Setup("strings", true);
    Ascii_SetScale(2.0f, 0.5f);
    Ascii_SetColor(COLOR_ARGB(0x80, 0x10, 0x20, 0x30));
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "AB C\nD");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 4);
    CHECK_EQ_INT(M_Sprite(0), 'A' - ' ');
    CHECK_EQ_INT(M_Sprite(1), 'B' - ' ');
    CHECK(M_X(1) - M_X(0) == 18.0f);
    CHECK(M_X(2) - M_X(0) == 54.0f);
    CHECK(M_X(3) == M_X(0));
    CHECK(M_Y(3) - M_Y(0) == 7.0f);
    CHECK(M_Width(0) == 16.0f);
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0x80, 0x10, 0x20, 0x30));
    M_Teardown();
}

TEST(the_small_font_takes_its_own_glyphs_and_spacing)
{
    M_Setup("small", true);
    Ascii_SetScale(2.0f, 2.0f);
    Ascii_AddFormatSmall((VEC3) { 100.0f, 50.0f, 0.0f }, "%d\n%c", 12, 'x');
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(M_Sprite(0), ASCII_FONT_GLYPHS + '1' - ' ');
    CHECK_EQ_INT(M_Sprite(2), ASCII_FONT_GLYPHS + 'x' - ' ');
    CHECK(M_X(1) - M_X(0) == 7.0f);
    CHECK(M_Y(2) - M_Y(0) == 18.0f);
    CHECK_EQ_INT(g_AsciiText->strings[0].font, ASCII_FONT_SMALL);
    M_Teardown();
}

TEST(a_shadow_draws_first_down_right_in_half_alpha_black)
{
    M_Setup("shadow", true);
    Ascii_SetShadow(true);
    Ascii_SetColor(COLOR_ARGB(0xff, 0x40, 0x50, 0x60));
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "A");
    Ascii_AddLateString((VEC3) { 100.0f, 150.0f, 0.0f }, "B");
    M_Draw();
    // The late queue draws first, without a shadow.
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    CHECK_EQ_INT(M_Sprite(0), 'B' - ' ');
    CHECK_EQ_INT(M_Color(0), COLOR_ARGB(0xff, 0x40, 0x50, 0x60));
    CHECK_EQ_INT(M_Sprite(1), 'A' - ' ');
    CHECK_EQ_INT(M_Color(1), COLOR_ARGB(0x7f, 0, 0, 0));
    CHECK(M_X(1) - M_X(2) == 2.0f && M_Y(1) - M_Y(2) == 2.0f);
    CHECK_EQ_INT(M_Color(2), COLOR_ARGB(0xff, 0x40, 0x50, 0x60));
    M_Teardown();
}

TEST(full_queues_ignore_more_strings)
{
    M_Setup("full", true);
    for (int32_t i = 0; i <= ASCII_STRING_COUNT; i++) {
        Ascii_AddFormat((VEC3) {}, "%d", i);
    }
    for (int32_t i = 0; i <= ASCII_LATE_STRING_COUNT; i++) {
        Ascii_AddLateString((VEC3) {}, "x");
    }
    CHECK_EQ_INT(g_AsciiText->string_count, ASCII_STRING_COUNT);
    CHECK_EQ_INT(g_AsciiText->late_string_count, ASCII_LATE_STRING_COUNT);
    CHECK(
        strcmp(g_AsciiText->strings[ASCII_STRING_COUNT - 1].text, "255") == 0);
    M_Teardown();
}

TEST(strings_select_their_stage_once_it_differs_from_the_last)
{
    M_Setup("play_area", true);
    Ascii_SetInPlayArea(true);
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "A");
    Ascii_SetInPlayArea(false);
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "B");
    Ascii_SetInPlayArea(true);
    Ascii_AddString((VEC3) { 100.0f, 50.0f, 0.0f }, "C");
    M_Draw();
    CHECK_EQ_INT(GfxRecorder_QuadCount(), 3);
    // The draw takes the play area as selected at its start, so a first
    // string in it draws through the stage selected before.
    CHECK(M_ScissorX(0) == 0.0f);
    CHECK(M_ScissorX(1) == 0.0f);
    CHECK(M_ScissorX(2) == 32.0f);
    CHECK_EQ_INT(Render_GetDraw()->view.id, ANM_VIEW_SCREEN);
    M_Teardown();
}

TEST(the_loading_sprite_starts_once_and_ends_at_its_interrupt)
{
    M_Setup("loading", true);
    const VEC3 pos = { 480.0f, 392.0f, 0.0f };
    Ascii_StartLoadingSprite(M_LOADING_SCRIPT, pos);
    const ANM_ID id = g_AsciiText->loading_sprite;
    const ANM_VM *const vm = Anm_Find(id);
    CHECK(vm != nullptr);
    CHECK_EQ_INT(vm->file, ASCII_SLOT);
    CHECK(vm->pos.x == 480.0f && vm->pos.y == 392.0f);
    Ascii_StartLoadingSprite(M_LOADING_SCRIPT, pos);
    CHECK_EQ_INT(g_AsciiText->loading_sprite, id);
    Ascii_StopLoadingSprite();
    CHECK_EQ_INT(g_AsciiText->loading_sprite, 0);
    CHECK(Anm_Find(id) != nullptr);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(id) == nullptr);
    M_Teardown();
}
