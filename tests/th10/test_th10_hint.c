#include "tests/test.h"
#include "th10/anm.h"
#include "th10/hint.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

static void M_Read(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    Hint_ReadTips(&reader);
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
    M_Read(m_File);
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
    Hint_Reset();
}

TEST(another_version_drops_the_tips)
{
    Hint_Reset();
    M_Read(m_File);
    M_Read("Version: 1.0\nStage: 1\nTips\nText: \"x\"\nEnd\n");
    int32_t count;
    Hint_GetTips(2, &count);
    CHECK_EQ_INT(count, 0);
    Hint_GetTips(1, &count);
    CHECK_EQ_INT(count, 0);
    Hint_Reset();
}

TEST(a_tip_shows_once_its_base_counted_its_delay_down)
{
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetStage(2);
    Hint_Reset();
    M_Read(m_File);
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
