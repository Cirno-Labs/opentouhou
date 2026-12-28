#include "tests/test.h"
#include "tests/test_strings.h"
#include "th05/background.h"
#include "th05/display/text.h"
#include "th05/transition.h"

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
static TRANSITION_TITLES m_Titles;
static TRANSITION_TITLES m_OtherTitles;
static const STAGE_SCRIPT m_Script = {
    .stage_title = "幻野　～ Phantom Land ",
    .stage_song_title = "Witching Dream",
    .boss_song_title = "かわいい悪魔　～ Innocence",
};

static const STAGE_SCRIPT m_OtherScript = {
    .stage_title = "幻夜　～ Phantom Night",
    .stage_song_title = "Selene's light",
    .boss_song_title = "少女綺想曲　～ Capriccio ",
};

static bool M_Contains(const VFS_SOURCE *source, const char *const path)
{
    return strcmp(path, "txt1.bb") == 0 || strcmp(path, "txt2.bb") == 0;
}

static RESULT M_Open(
    VFS_SOURCE *source, const char *const path, VFS_MODE mode,
    READER *const out)
{
    m_OpenCount++;
    if (strcmp(path, "txt1.bb") == 0) {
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
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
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
    CHECK(Result_Ignore(Transition_LoadTitles(
        &m_Script, &m_Font, Arena_Allocator(&m_Memory), &m_Titles)));
    CHECK(Result_Ignore(Transition_LoadTitles(
        &m_OtherScript, &m_Font, Arena_Allocator(&m_Memory), &m_OtherTitles)));
    memset(&m_Background, 0, sizeof(m_Background));
    m_DrawCount = 0;
    m_InvalidCount = 0;
    Text_InitRam();
    Transition_Begin();
    Transition_StartStage(&m_Assets, &m_Titles, STAGE_ONE);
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

TEST(ordinary_dialogue_starts_at_once_and_resumes_without_repeating_prefix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_ORDINARY);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_DIALOGUE);
    CHECK(step.set_tone);
    CHECK_EQ_INT(step.tone, 60);
    CHECK(step.add_graze);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 1);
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
    CHECK_EQ_INT(g_Transition->departure_frame, 2);
    for (size_t frame = 2; frame < 416; frame++) {
        step = Transition_UpdateDeparture();
        CHECK_EQ_INT(step.event, TRANSITION_CONTINUE);
        CHECK(!step.commit_score);
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_FADE);
    CHECK(step.commit_score);
    CHECK(step.record_stage_score);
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

TEST(final_and_extra_commit_the_score_and_end_before_the_suffix)
{
    M_Enter();
    Transition_BeginDeparture(DEPARTURE_FINAL);
    TRANSITION_STEP step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_ALL_CLEAR);
    CHECK(step.add_graze);
    CHECK(step.reset_homing);
    for (size_t frame = 2; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_GAME);
    CHECK(step.set_tone);
    CHECK(step.commit_score);
    CHECK(step.record_stage_score);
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
    CHECK(step.reset_homing);
    CHECK(!step.set_tone);
    CHECK_EQ_INT(g_Transition->departure_frame, 2);
    for (size_t frame = 2; frame < 416; frame++) {
        Transition_UpdateDeparture();
    }
    step = Transition_UpdateDeparture();
    CHECK_EQ_INT(step.event, TRANSITION_END_EXTRA);
    CHECK(step.commit_score);
    CHECK(!step.record_stage_score);
    CHECK(!step.reset_homing);
    CHECK_EQ_INT(g_Transition->departure_frame, 416);
    M_End();
}

TEST(loaded_titles_follow_dissolve_boundaries_and_original_invalidation)
{
    M_PrepareAssets();
    CHECK_EQ_INT(m_OpenCount, 2);
    CHECK_EQ_INT(m_Assets.blank_row.count, 48);
    CHECK_EQ_INT(m_Titles.stage_width, 22);
    CHECK_EQ_INT(m_Titles.stage_song_width, 14);
    CHECK_EQ_INT(m_Titles.boss_song_width, 26);
    CHECK_EQ_INT(m_OtherTitles.boss_song_width, 25);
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

TEST(stage_binding_keeps_boss_clock_and_current_dissolve_cel)
{
    M_PrepareAssets();
    Transition_StartBossTitle();
    for (unsigned frame = 0; frame < 10; frame++) {
        Transition_UpdateOverlay(false, false);
    }
    Transition_StartStage(&m_Assets, &m_OtherTitles, STAGE_TWO);
    Transition_StartBossTitle();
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

TEST(survivor_titles_replace_the_boss_song)
{
    M_PrepareAssets();
    CHECK_EQ_INT(m_Assets.survivor_song_widths[0], 27);
    CHECK_EQ_INT(m_Assets.survivor_song_widths[1], 29);
    Transition_StartSurvivorTitle(true);
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_BOSS_TITLES);
    M_FreeAssets();
}

TEST(survivor_titles_of_any_length_load_and_draw)
{
    char text[2048];
    int at = snprintf(text, sizeof(text), "STAGE_MUSIC_YUKI = '");
    for (int i = 0; i < 300; i++) {
        at += snprintf(&text[at], sizeof(text) - (size_t)at, "紅");
    }
    snprintf(&text[at], sizeof(text) - (size_t)at, "'\n");
    TestStrings_Load(text);
    M_PrepareAssets();
    CHECK_EQ_INT(m_Assets.survivor_songs[1].count, 300);
    CHECK_EQ_INT(m_Assets.survivor_song_widths[1], UINT8_MAX);
    Transition_StartSurvivorTitle(true);
    for (unsigned frame = 0; frame < 256; frame++) {
        Transition_UpdateOverlay(false, false);
        Transition_InvalidateTitles();
    }
    CHECK_EQ_INT(g_Transition->overlay, OVERLAY_NONE);
    M_FreeAssets();
    TestStrings_Load(nullptr);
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
    Transition_StartStage(&m_Assets, &m_OtherTitles, STAGE_TWO);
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
    Arena_Create(&m_Memory, "TH05 test", 64 * 1024 * 1024);
    m_Truncated = true;
    VFS *const files = M_Files();
    const TEXT_FONT font = {};
    CHECK(!Result_Ignore(
        Transition_Load(files, &font, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK_EQ_INT(m_Assets.masks.bytes[0][0], 0);
    m_Truncated = false;
    CHECK(!Result_Ignore(
        Transition_Load(files, &font, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK_EQ_INT(m_Assets.blank_row.count, 0);
    TRANSITION_TITLES titles;
    CHECK(!Result_Ignore(Transition_LoadTitles(
        &m_Script, &font, Arena_Allocator(&m_Memory), &titles)));
    CHECK_EQ_INT(titles.stage.count, 0);
    CHECK_EQ_INT(titles.stage_width, 0);
    Vfs_Destroy(files);
    Arena_Free(&m_Memory);
}

TEST(dream_max_popup_shifts_in_ten_glyphs_and_slides_to_the_center)
{
    M_PrepareAssets();
    Transition_ShowPopup(TRANSITION_POPUP_DREAM_MAX);
    Transition_UpdatePopup();
    CHECK_EQ_INT(g_Text->codes[2][32], M_Gaiji(2));
    CHECK_EQ_INT(g_Text->codes[2][50], M_Gaiji(0x65));
    for (unsigned frame = 1; frame < 9; frame++) {
        Transition_UpdatePopup();
    }
    CHECK_EQ_INT(g_Text->codes[2][32], M_Gaiji(2));
    CHECK_EQ_INT(g_Text->codes[2][34], M_Gaiji(0x65));
    CHECK_EQ_INT(g_Text->codes[2][50], M_Gaiji(0x6d));
    for (unsigned frame = 9; frame < 17; frame++) {
        Transition_UpdatePopup();
    }
    CHECK_EQ_INT(g_Text->codes[2][18], M_Gaiji(0x65));
    CHECK_EQ_INT(g_Text->codes[2][36], M_Gaiji(0x6e));
    CHECK_EQ_INT(g_Text->codes[2][38], ' ');
    M_FreeAssets();
}

TEST(bonus_popup_shows_seven_digits_and_a_fixed_zero)
{
    M_PrepareAssets();
    Transition_SetBonus(1234567);
    Transition_ShowPopup(TRANSITION_POPUP_BONUS);
    for (unsigned frame = 0; frame < 32; frame++) {
        Transition_UpdatePopup();
    }
    CHECK_EQ_INT(g_Text->codes[2][16], M_Gaiji(0x58));
    CHECK_EQ_INT(g_Text->codes[2][28], M_Gaiji(0xa1));
    CHECK_EQ_INT(g_Text->codes[2][40], M_Gaiji(0xa7));
    CHECK_EQ_INT(g_Text->codes[2][42], M_Gaiji(0xa0));
    M_FreeAssets();
}
