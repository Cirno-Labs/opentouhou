#include "tests/test.h"
#include "tests/test_strings.h"
#include "th04/background.h"
#include "th04/display/text.h"
#include "th04/transition.h"

#include "core/base/arena.h"

#include <stdio.h>

static BACKGROUND m_Background;

const BACKGROUND *const g_Background = &m_Background;

static uint8_t m_MaskOut[2050];
static uint8_t m_MaskIn[2048];
static bool m_Truncated;
static size_t m_OpenCount;
static TEXT_FONT m_Font;
static TRANSITION_ASSETS m_Assets;
static ARENA m_Memory;
static size_t m_DrawCount;
static size_t m_InvalidCount;
static uint8_t m_FirstCel;
static int16_t m_FirstTop;
static int16_t m_FirstLeft;
static const uint8_t m_StageWidths[] = { 22, 22, 22, 18, 28, 24, 24, 44 };
static const uint8_t m_BgmWidths[] = {
    14, 14, 28, 17, 26, 11, 26, 16, 26, 10, 30, 10, 25, 21, 29, 26, 25,
};

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strcmp(path, "txt.bb") == 0 || strcmp(path, "txt2.bb") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    m_OpenCount++;
    if (strcmp(path, "txt.bb") == 0) {
        Reader_OpenBuffer(out, m_MaskOut, sizeof(m_MaskOut), path);
    } else {
        Reader_OpenBuffer(
            out, m_MaskIn, m_Truncated ? 1023 : sizeof(m_MaskIn), path);
    }
    return OK;
}

static void M_Close(VFS_SOURCE *source)
{
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static VFS_SOURCE m_Source = {
    .funcs = &m_SourceFuncs,
    .name = "authored masks",
};

void Draw_DissolveMask(
    const uint8_t bytes[128], const int16_t left, const int16_t top,
    const uint8_t color)
{
    if (m_DrawCount++ == 0) {
        m_FirstCel = bytes[0];
        m_FirstTop = top;
        m_FirstLeft = left;
    }
    CHECK(color == 11 || color == 15);
}

void Background_Invalidate(
    const MATH16_VECTOR center, const uint16_t width, const uint16_t height)
{
    CHECK_EQ_INT(center.x, 3072);
    CHECK(center.y == 168 * 16 || center.y == 200 * 16 || center.y == 360 * 16);
    CHECK_EQ_INT(width, 384);
    CHECK_EQ_INT(height, 32);
    m_InvalidCount++;
}

static VFS *M_Files(void)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "main", &m_Source, 0);
    return files;
}

static void M_PrepareAssets(void)
{
    Arena_Create(&m_Memory, "TH04 test", 64 * 1024 * 1024);
    m_Truncated = false;
    m_OpenCount = 0;
    for (size_t i = 0; i < sizeof(m_MaskOut); i++) {
        m_MaskOut[i] = i / 128;
    }
    for (size_t i = 0; i < sizeof(m_MaskIn); i++) {
        m_MaskIn[i] = 16 + i / 128;
    }
    uint8_t *const rom = Mem_AllocZ(288768);
    READER reader;
    Reader_OpenBuffer(&reader, rom, 288768, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &m_Font.rom)));
    Reader_Close(&reader);
    Mem_Free(rom);
    VFS *const files = M_Files();
    CHECK(Result_Ignore(Transition_Load(
        files, &m_Font, Arena_Allocator(&m_Memory), &m_Assets)));
    Vfs_Destroy(files);
    memset(&m_Background, 0, sizeof(m_Background));
    m_DrawCount = 0;
    m_InvalidCount = 0;
    Text_InitRam();
    Transition_Begin();
    Transition_StartStage(&m_Assets, STAGE_ONE, CHARACTER_REIMU);
}

static void M_FreeAssets(void)
{
    Transition_End();
    FontAssets_Free(&m_Font);
    Arena_Free(&m_Memory);
    Text_ShutdownRam();
}

static uint16_t M_Gaiji(const uint8_t glyph)
{
    return (uint16_t)(((glyph & 127) << 8) | (0x56 + (glyph >> 7)));
}

static void M_Enter(void)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        CHECK_EQ_INT(Transition_UpdateOverlay(false, false), OVERLAY_NO_EVENT);
    }
    CHECK_EQ_INT(Transition_UpdateOverlay(false, false), OVERLAY_START_TITLES);
}

static void M_End(void)
{
    Transition_End();
    Text_ShutdownRam();
}

TEST(entry_and_leave_share_the_clock_and_keep_zero_boundary)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        const OVERLAY_EVENT event = Transition_UpdateOverlay(false, false);
        CHECK_EQ_INT(event, OVERLAY_NO_EVENT);
        if (frame == 8) {
            CHECK_EQ_INT(g_Text->codes[1][4], 0x3f56);
            CHECK_EQ_INT(g_Text->codes[1][5], 0xbf56);
            CHECK_EQ_INT(g_Text->attributes[1][4], TEXT_BLACK);
        }
    }
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_ENTER);
    CHECK_EQ_INT(Transition_UpdateOverlay(false, false), OVERLAY_START_TITLES);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_TITLES);
    CHECK_EQ_INT(g_Text->codes[23][51], ' ');
    CHECK_EQ_INT(g_Text->attributes[23][51], TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[24][51], 0);
    Transition_BeginDeparture(DEPARTURE_ORDINARY);
    Transition_UpdateDeparture();
    Transition_ResumeDeparture();
    while (Transition_UpdateDeparture().event != TRANSITION_FADE) {
        CHECK(g_Transition->departure_frame <= 416);
    }
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    for (size_t frame = 0; frame < 72; frame++) {
        Transition_UpdateOverlay(false, false);
    }
    CHECK_EQ_INT(g_Transition->overlay_time, 0);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_LEAVE);
    CHECK_EQ_INT(g_Text->codes[1][4], 0x3f56);
    Transition_UpdateOverlay(false, false);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    CHECK_EQ_INT(g_Text->codes[1][4], ' ');
    CHECK_EQ_INT(g_Text->attributes[1][4], TEXT_BLACK | TEXT_REVERSE);
    M_End();
}

TEST(demo_completion_writes_the_compiled_nine_glyph_marker)
{
    Text_InitRam();
    Transition_Begin();
    for (size_t frame = 0; frame < 72; frame++) {
        Transition_UpdateOverlay(true, false);
    }
    CHECK_EQ_INT(Transition_UpdateOverlay(true, false), OVERLAY_START_DEMO);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    CHECK_EQ_INT(g_Text->codes[12][18], 0x2d57);
    CHECK_EQ_INT(g_Text->codes[12][19], 0xad57);
    CHECK_EQ_INT(g_Text->codes[12][34], 0x4257);
    CHECK_EQ_INT(g_Text->codes[12][35], 0xc257);
    CHECK_EQ_INT(g_Text->codes[12][36], ' ');
    CHECK_EQ_INT(g_Text->attributes[12][18], TEXT_YELLOW | TEXT_BLINK);
    CHECK_EQ_INT(g_Text->attributes[12][35], TEXT_YELLOW | TEXT_BLINK);
    CHECK_EQ_INT(g_Text->attributes[12][36], TEXT_WHITE);
    M_End();
}

TEST(ordinary_dialogue_resumes_without_repeating_prefix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_ORDINARY);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_DIALOGUE);
    CHECK(step.set_tone);
    CHECK_EQ_INT(step.tone, 60);
    CHECK(step.add_graze);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 0);
    for (size_t frame = 0; frame < 20; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
        CHECK(!step.set_tone);
        CHECK(!step.add_graze);
        CHECK(!step.reset_homing);
    }
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_BONUS);
    CHECK(!step.set_tone);
    CHECK(!step.add_graze);
    CHECK(step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
    for (size_t frame = 1; frame < 416; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_FADE);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_LEAVE);
    CHECK_EQ_INT(g_Transition->overlay_time, 72);
    CHECK_EQ_INT(g_Transition->departure_frame, 417);
    CHECK(step.reset_homing);
    for (size_t frame = 417; frame < 488; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_NEXT_STAGE);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 488);
    CHECK_EQ_INT(g_Transition->departure, DEPARTURE_DELAY);
    for (size_t frame = 0; frame < 20; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
        CHECK(!step.set_tone);
        CHECK(!step.reset_homing);
        CHECK_EQ_INT(g_Transition->departure_frame, 488);
    }
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
    CHECK(!step.set_tone);
    CHECK(step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 489);
    M_End();
}

TEST(final_and_extra_end_before_the_actor_suffix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_FINAL);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_ALL_CLEAR);
    CHECK(step.add_graze);
    CHECK(step.reset_homing);
    for (size_t frame = 1; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_GAME);
    CHECK(step.set_tone);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 416);
    CHECK_EQ_INT(g_Transition->departure, DEPARTURE_ENDED);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_TITLES);
    step = Transition_UpdateDeparture();
    CHECK(!step.set_tone);
    Transition_BeginDeparture(DEPARTURE_EXTRA_FINAL);
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_DIALOGUE);
    CHECK(step.add_graze);
    Transition_ResumeDeparture();
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_ALL_CLEAR);
    CHECK(!step.reset_homing);
    CHECK(!step.set_tone);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
    step = Transition_UpdateDeparture();
    CHECK(step.reset_homing);
    for (size_t frame = 2; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_EXTRA);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 416);
    M_End();
}

TEST(loaded_titles_follow_dissolve_boundaries_and_original_invalidation)
{
    M_PrepareAssets();
    CHECK_EQ_INT(m_OpenCount, 2);
    CHECK_EQ_INT(m_Assets.blank_row.count, 48);
    CHECK_EQ_INT(
        memcmp(m_Assets.stage_widths, m_StageWidths, sizeof(m_StageWidths)), 0);
    CHECK_EQ_INT(
        memcmp(m_Assets.bgm_widths, m_BgmWidths, sizeof(m_BgmWidths)), 0);
    CHECK_EQ_INT(m_Assets.masks.bytes[23][127], 23);
    for (unsigned frame = 0; frame < 73; frame++) {
        Transition_UpdateOverlay(false, false);
    }
    m_Background.scroll_line = 399;
    for (unsigned frame = 0; frame <= 225; frame++) {
        m_DrawCount = 0;
        m_InvalidCount = 0;
        Transition_UpdateOverlay(false, true);
        Transition_InvalidateTitles();
        if (frame == 0) {
            CHECK_EQ_INT(m_DrawCount, 26);
            CHECK_EQ_INT(m_FirstCel, 16);
            CHECK_EQ_INT(m_FirstTop, 167);
            CHECK_EQ_INT(m_FirstLeft, 160);
        } else if (frame == 25) {
            CHECK_EQ_INT(m_FirstCel, 22);
            CHECK_EQ_INT(g_Text->codes[11][21], M_Gaiji(0xbc));
        } else if (frame == 33) {
            CHECK_EQ_INT(m_DrawCount, 0);
            CHECK_EQ_INT(m_InvalidCount, 3);
        } else if (frame == 34) {
            CHECK_EQ_INT(m_InvalidCount, 0);
        } else if (frame == 192) {
            CHECK_EQ_INT(m_FirstCel, 0);
            CHECK_EQ_INT(m_InvalidCount, 3);
        } else if (frame == 224) {
            CHECK_EQ_INT(m_DrawCount, 0);
            CHECK_EQ_INT(g_Transition->overlay, OVERLAY_TITLES);
        } else if (frame == 225) {
            CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
            CHECK_EQ_INT(m_InvalidCount, 0);
        }
    }
    CHECK_EQ_INT(m_OpenCount, 2);
    M_FreeAssets();
}

TEST(titles_of_any_length_load_and_draw)
{
    char text[2048];
    int at = snprintf(text, sizeof(text), "STAGE_TITLE_1_REIMU = '");
    for (int i = 0; i < 300; i++) {
        at += snprintf(&text[at], sizeof(text) - (size_t)at, "幻");
    }
    at +=
        snprintf(&text[at], sizeof(text) - (size_t)at, "'\nSTAGE_MUSIC_1 = '");
    for (int i = 0; i < 300; i++) {
        at += snprintf(&text[at], sizeof(text) - (size_t)at, "W");
    }
    snprintf(&text[at], sizeof(text) - (size_t)at, "'\n");
    TestStrings_Load(text);
    M_PrepareAssets();
    CHECK_EQ_INT(m_Assets.stage_titles[0].count, 300);
    CHECK_EQ_INT(m_Assets.stage_widths[0], UINT8_MAX);
    CHECK_EQ_INT(m_Assets.bgm_titles[0].count, 300);
    CHECK_EQ_INT(m_Assets.bgm_widths[0], UINT8_MAX);
    for (unsigned frame = 0; frame < 73; frame++) {
        Transition_UpdateOverlay(false, false);
    }
    m_Background.scroll_line = 399;
    for (unsigned frame = 0; frame <= 225; frame++) {
        Transition_UpdateOverlay(false, true);
        Transition_InvalidateTitles();
    }
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    M_FreeAssets();
    TestStrings_Load(nullptr);
}

TEST(stage_binding_keeps_boss_clock_and_current_dissolve_cel)
{
    M_PrepareAssets();
    Transition_StartBossTitle(15);
    for (unsigned frame = 0; frame < 10; frame++) {
        Transition_UpdateOverlay(false, false);
    }
    Transition_StartStage(&m_Assets, STAGE_TWO, CHARACTER_MARISA);
    Transition_StartBossTitle(16);
    m_DrawCount = 0;
    Transition_UpdateOverlay(false, false);
    CHECK_EQ_INT(m_FirstCel, 18);
    CHECK_EQ_INT(m_FirstLeft, 168);
    Transition_StopOverlay();
    m_DrawCount = 0;
    Transition_UpdateOverlay(false, false);
    CHECK_EQ_INT(m_DrawCount, 0);
    M_FreeAssets();
}

TEST(popup_preemption_and_stage_binding_retain_the_original_clock)
{
    M_PrepareAssets();
    Text_PutGaiji(4, 23, 3, TEXT_YELLOW);
    Transition_ShowPopup(TRANSITION_POPUP_EXTEND);
    for (unsigned frame = 0; frame < 16; frame++) {
        Transition_UpdatePopup();
    }
    Transition_ShowPopup(TRANSITION_POPUP_HISCORE);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][23], M_Gaiji(0x48));
    for (unsigned frame = 17; frame < 64; frame++) {
        Transition_UpdatePopup();
    }
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[23][4], ' ');
    CHECK_EQ_INT(g_Text->attributes[23][4], TEXT_WHITE);
    CHECK_EQ_INT(g_Text->codes[23][52], 0);
    CHECK_EQ_INT(g_Text->codes[2][50], M_Gaiji(0x40));
    Transition_StartStage(&m_Assets, STAGE_TWO, CHARACTER_REIMU);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][50], M_Gaiji(0x40));
    Transition_ShowPopup(TRANSITION_POPUP_HISCORE);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][48], M_Gaiji(0x40));
    CHECK_EQ_INT(g_Text->codes[2][50], M_Gaiji(0x41));
    M_FreeAssets();
}

TEST(bonus_payload_updates_without_restarting_the_popup)
{
    M_PrepareAssets();
    Transition_SetBonus(12345);
    Transition_ShowPopup(TRANSITION_POPUP_BONUS);
    for (unsigned frame = 0; frame < 32; frame++) {
        Transition_UpdatePopup();
    }
    CHECK_EQ_INT(g_Text->codes[2][32], M_Gaiji(0xa1));
    CHECK_EQ_INT(g_Text->codes[2][40], M_Gaiji(0xa5));
    CHECK_EQ_INT(g_Text->codes[2][42], M_Gaiji(0xa0));
    Transition_SetBonus(0);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][32], M_Gaiji(2));
    CHECK_EQ_INT(g_Text->codes[2][40], M_Gaiji(0xa0));
    M_FreeAssets();
}

TEST(popup_overhang_erasure_keeps_the_multicharacter_jis_pair)
{
    M_PrepareAssets();
    Transition_ShowPopup(TRANSITION_POPUP_HISCORE);
    for (unsigned frame = 0; frame < 8; frame++) {
        Transition_UpdatePopup();
    }
    Text_FillAttributes(50, 2, 51, 2, TEXT_BLUE);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][50], 0x2000);
    CHECK_EQ_INT(g_Text->codes[2][51], 0x2080);
    CHECK_EQ_INT(g_Text->attributes[2][50], TEXT_WHITE);
    CHECK_EQ_INT(g_Text->attributes[2][51], TEXT_WHITE);
    M_FreeAssets();
}

TEST(truncated_masks_and_unavailable_fonts_fail_the_load)
{
    Arena_Create(&m_Memory, "TH04 test", 64 * 1024 * 1024);
    m_Truncated = true;
    VFS *const files = M_Files();
    const TEXT_FONT font = {};
    CHECK(!Result_Ignore(
        Transition_Load(files, &font, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK_EQ_INT(m_Assets.masks.bytes[0][0], 0);
    m_Truncated = false;
    CHECK(!Result_Ignore(
        Transition_Load(files, &font, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK_EQ_INT(m_Assets.stage_titles[0].count, 0);
    Vfs_Destroy(files);
    Arena_Free(&m_Memory);
}
