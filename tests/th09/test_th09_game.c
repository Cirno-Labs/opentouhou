#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_anm_builder.h"
#include "tests/th09/th09_data.h"
#include "th09/game.h"

#include "core/base/memory.h"
#include "stg/chain.h"

static uint16_t m_SeenWords[SIDE_COUNT];

static CHAIN_STATUS M_See(void *const arg)
{
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        m_SeenWords[side] = g_Buttons[side].word;
    }
    return CHAIN_CONTINUE;
}

TEST(tick_reads_every_input_before_the_other_calcs)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    AnmBuilder_Add(&builder, 16, 16, "@");
    char *const directory = TestDir_Prepare("tick");
    AnmBuilder_WriteFile(&builder, directory, "text.anm");
    AnmBuilder_WriteFile(&builder, directory, "ascii.anm");
    AnmBuilder_WriteFile(&builder, directory, "capture.anm");
    // The title, which the first calc begins.
    AnmBuilder_WriteFile(&builder, directory, "title01.anm");
    AnmBuilder_WriteFile(&builder, directory, "resulttext.anm");
    Th09Data_OpenFiles(directory);
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT] = {
        { .shoot = true },
        { .bomb = true },
    };
    CHECK(Game_Tick(input));
    CHECK_EQ_INT(m_SeenWords[SIDE_P1], BUTTONS_MASK_shoot);
    CHECK_EQ_INT(m_SeenWords[SIDE_P2], BUTTONS_MASK_bomb);
    CHECK_EQ_INT(
        m_SeenWords[SIDE_SHARED], BUTTONS_MASK_shoot | BUTTONS_MASK_bomb);
    Game_Shutdown();
    Th09Data_Unmount();
    Mem_Free(directory);
}
