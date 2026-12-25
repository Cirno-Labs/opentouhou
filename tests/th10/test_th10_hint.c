#include "tests/test.h"
#include "th10/anm.h"
#include "th10/hint.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

static void M_Read(const char *const text, const bool record)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    Hint_ReadTips(&reader, record);
    Reader_Close(&reader);
}

static const char m_File[] = //
    "# tips\n"
    "Version: 0.0\n"
    "Stage: 2\n"
    "Tips\n"
    "  Pos: 100, 200\n"
    "  Text: \"Graze \"here\"\" # a comment\n"
    "  Count: 3\n"
    "  Base: boss_card_12\n"
    "  Align: right\n"
    "  Scale: 9\n"
    "  Color: 255, 128, 1\n"
    "  Alpha: 16\n"
    "End\n"
    "Tips\n"
    "  Text: \"Plain\"\n"
    "End\n"
    "StageEnd\n"
    "Stage: 8\n"
    "Tips\n"
    "  Text: \"Lost\"\n"
    "End\n";

TEST(a_tip_file_fills_the_stages_tips)
{
    Hint_Reset();
    M_Read(m_File, false);
    int32_t count;
    const HINT_TIP *const tips = Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 2);
    CHECK(tips[0].pos.x == 100.0f && tips[0].pos.y == 200.0f);
    CHECK(strcmp(tips[0].text, "Graze \"here\"") == 0);
    CHECK_EQ_INT(tips[0].delay, 3);
    CHECK_EQ_INT(tips[0].base, 53);
    CHECK_EQ_INT(tips[0].align, HINT_ALIGN_RIGHT);
    CHECK(tips[0].scale == 4.0f);
    CHECK(tips[0].width == 12.0f * 4.0f * 7.5f);
    CHECK_EQ_INT((int32_t)tips[0].color, 0x10ff8001);
    // The second takes the defaults.
    CHECK_EQ_INT(tips[1].time, 300);
    CHECK(tips[1].scale == 1.0f);
    CHECK_EQ_INT((int32_t)tips[1].color, (int32_t)0xffffffffu);
    CHECK_EQ_INT(tips[1].align, HINT_ALIGN_CENTER);
    // Only hint_auto.txt's tips go to the record.
    Hint_GetRecords(2, &count);
    CHECK_EQ_INT(count, 0);
    M_Read(m_File, true);
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 4);
    Hint_GetRecords(2, &count);
    CHECK_EQ_INT(count, 2);
    Hint_Reset();
}

TEST(another_version_drops_the_tips)
{
    Hint_Reset();
    M_Read(m_File, true);
    M_Read("Version: 1.0\nStage: 1\nTips\nText: \"x\"\nEnd\n", true);
    int32_t count;
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 0);
    Hint_GetTips(1, &count);
    CHECK_EQ_INT(count, 0);
    Hint_GetRecords(2, &count);
    CHECK_EQ_INT(count, 0);
    Hint_Reset();
}

TEST(a_tip_shows_once_its_base_counted_its_delay_down)
{
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetStage(2);
    Hint_Reset();
    M_Read(m_File, false);
    int32_t count;
    // The plain tip waits for no frame; the other for boss_card_12.
    Hint_Update();
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 1);
    Hint_Update();
    Hint_Update();
    Hint_Update();
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 1);
    Hint_SetBase(53);
    Hint_Update();
    Hint_Update();
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 1);
    Hint_Update();
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 0);
    Hint_Remove();
    Anm_Shutdown();
}

// Counts frames of the stage, and of base since it was set.
static void M_CountFrames(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Hint_CountFrame();
    }
}

TEST(a_caution_tip_comes_60_frames_before_the_death)
{
    Session_Reset();
    Session_SetStage(3);
    Hint_Reset();
    Hint_ResetFrames();
    M_CountFrames(100);
    Hint_AddCaution((VEC3) { 10.0f, 20.0f, 0.0f });
    int32_t count;
    // It goes to the record only, so it never shows in this run.
    Hint_GetTips(3, &count);
    CHECK_EQ_INT(count, 0);
    const HINT_TIP *tips = Hint_GetRecords(3, &count);
    CHECK_EQ_INT(count, 1);
    CHECK(strcmp(tips[0].text, "Caution!") == 0);
    CHECK(tips[0].pos.x == 10.0f && tips[0].pos.y == 20.0f);
    CHECK_EQ_INT(tips[0].delay, 40);
    CHECK_EQ_INT(tips[0].base, 0);
    CHECK_EQ_INT(tips[0].align, HINT_ALIGN_CENTER);
    CHECK_EQ_INT(tips[0].time, 90);
    CHECK_EQ_INT((int32_t)tips[0].color, (int32_t)0xffff8080u);
    CHECK_EQ_INT(tips[0].remain, 30);
    CHECK(tips[0].scale == 1.0f);
    CHECK(tips[0].width == 0.0f);
    // Outside start, the base's frames count, and a tip is due at least
    // a frame later.
    M_CountFrames(20);
    Hint_SetBase(6);
    M_CountFrames(70);
    Hint_SetBase(6);
    Hint_AddCaution((VEC3) {});
    Hint_SetBase(7);
    M_CountFrames(59);
    Hint_AddCaution((VEC3) {});
    tips = Hint_GetRecords(3, &count);
    CHECK_EQ_INT(count, 3);
    CHECK_EQ_INT(tips[1].delay, 10);
    CHECK_EQ_INT(tips[1].base, 6);
    CHECK_EQ_INT(tips[2].delay, 1);
    CHECK_EQ_INT(tips[2].base, 7);
    Hint_Reset();
}

TEST(each_death_wears_the_remain_of_its_stages_records_down)
{
    Session_Reset();
    Session_SetStage(2);
    Hint_Reset();
    M_Read(m_File, true);
    M_Read(
        "Version: 0.0\nStage: 2\nTips\nText: \"x\"\nRemain: 1\nEnd\n"
        "StageEnd\nStage: 3\nTips\nText: \"y\"\nRemain: 5\nEnd\n",
        true);
    int32_t count;
    const HINT_TIP *tips = Hint_GetRecords(2, &count);
    CHECK_EQ_INT(count, 3);
    CHECK_EQ_INT(tips[0].remain, -1);
    CHECK_EQ_INT(tips[2].remain, 1);
    Hint_AddCaution((VEC3) {});
    Hint_AddCaution((VEC3) {});
    tips = Hint_GetRecords(2, &count);
    CHECK_EQ_INT(count, 5);
    CHECK_EQ_INT(tips[0].remain, -1);
    CHECK_EQ_INT(tips[2].remain, 0);
    CHECK_EQ_INT(tips[3].remain, 29);
    CHECK_EQ_INT(tips[4].remain, 30);
    tips = Hint_GetRecords(3, &count);
    CHECK_EQ_INT(tips[0].remain, 5);
    // The tips to show keep theirs.
    tips = Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 3);
    CHECK_EQ_INT(tips[2].remain, 1);
    Hint_Reset();
}
