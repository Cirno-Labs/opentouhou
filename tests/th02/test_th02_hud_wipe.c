#include "tests/test.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_vsync.h"
#include "th02/hud.h"

#include "core/base/utils.h"

#include <string.h>

TEST(wipe_draws_all_cels_with_two_count_waits_and_preserves_border)
{
    for (unsigned leave = 0; leave < 2; leave++) {
        TestTram_Fill(0x34, 0xcd);
        static TEST_TRAM border;
        TestTram_Read(&border);
        TestVSync_Set(91, 37, 0);
        const uint64_t edges = g_WaitVSync->edges;
        HUD_WIPE overlay;
        Hud_BeginWipe(&overlay, leave != 0);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_WaitVSync->count2, 37);
        CHECK_EQ_INT(g_WaitVSync->edges, edges);
        for (unsigned frame = 0; frame < 21; frame++) {
            static TEST_TRAM expected;
            expected = border;
            for (int x = 0; x < 24; x++) {
                const int step = (int)frame - x / 2;
                const unsigned cel = CLAMP(step, 0, 8);
                for (unsigned y = 1; y <= 23; y++) {
                    const uint16_t glyph = (leave != 0 ? 0xcf : 0xf1) + cel;
                    const uint16_t code = ((glyph - 128) << 8) | 0x57;
                    const size_t cell = y * TRAM_COLUMNS + 4 + x * 2;
                    expected.cells[cell] = (TEST_TRAM_CELL) { code, 1 };
                    expected.cells[cell + 1] =
                        (TEST_TRAM_CELL) { code | 0x8000, 1 };
                }
            }
            CHECK(TestTram_Equals(&expected));
            for (unsigned i = 0; i < 4; i++) {
                CHECK(!Hud_UpdateWipe(&overlay));
            }
            Wait_VSync();
            CHECK(!Hud_UpdateWipe(&overlay));
            CHECK(TestTram_Equals(&expected));
            Wait_VSync();
            CHECK_EQ_INT(Hud_UpdateWipe(&overlay), frame == 20);
        }
        CHECK_EQ_INT(g_WaitVSync->count2, 79);
        CHECK_EQ_INT(g_WaitVSync->edges, edges + 42);
        CHECK_EQ_INT(g_WaitVSync->count1, 2);
        static TEST_TRAM final;
        TestTram_Read(&final);
        CHECK(Hud_UpdateWipe(&overlay));
        CHECK(TestTram_Equals(&final));
        CHECK_EQ_INT(overlay.frame, 21);
    }
}
