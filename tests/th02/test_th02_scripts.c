#include "tests/test.h"
#include "tests/test_allocator.h"
#include "th02/assets/loaders/scripts.h"

#include <string.h>

TEST(bonus_cache_decodes_the_built_in_labels_and_frees_cleanly)
{
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&owned);
    BONUS_ASSETS assets;
    CHECK(Result_Ignore(Scripts_LoadBonusLabels(&owned.allocator, &assets)));
    for (size_t i = 0; i < 10; i++) {
        CHECK(assets.labels[i].count > 0);
    }
    CHECK(assets.point.count > 0);
    CHECK(assets.times.count > 0);
    CHECK(assets.equals.count > 0);
    Scripts_FreeBonusLabels(&assets);
    Scripts_FreeBonusLabels(&assets);
    CHECK_EQ_INT(owned.live_blocks, 0);
    CHECK_EQ_INT(owned.live_bytes, 0);
    CHECK_EQ_INT(owned.size_errors, 0);
}

TEST(built_in_table_loads_and_frees_cleanly)
{
    TEST_ALLOCATOR owned;
    TestAllocator_Init(&owned);
    STAGE_TITLE_ASSETS assets;
    CHECK(Result_Ignore(Scripts_LoadStageTitles(&owned.allocator, &assets)));
    const char *const expected_stages[] = {
        "紫野　～ Purple Dawn",       "雷獣　～Midnight Rainstorm",
        "紅夢　～ Scarlet Dream",     "霊魔　～Revengeful Ghost",
        "封魔　～東方封魔録 and ...", "異空　～for Lunatic Gamers",
    };
    for (size_t i = 0; i < ARRAY_SIZE(expected_stages); i++) {
        CHECK(strcmp(assets.stages[i].text, expected_stages[i]) == 0);
    }
    const char *const expected_music[] = {
        "　 博麗　～Eastern Wind ", "　  She's in a temper!! ",
        "　   End of Daylight　  ", "   　 やみのちから　　  ",
        "　　　　　幻夢界　　　　", " 　　　死を賭して　　　 ",
        "ひもろぎ、むらさきにもえ", "   　 恋色マジック 　   ",
        "　東方封魔録　～幽幻乱舞", "   Complete Darkness    ",
        "   　 エキストララブ    ", "  戦車むすめのみるゆめ  ",
    };
    for (size_t i = 0; i < ARRAY_SIZE(expected_music); i++) {
        CHECK(strcmp(assets.music[i].text, expected_music[i]) == 0);
    }
    for (unsigned i = 0; i < 6; i++) {
        CHECK(assets.stages[i].count > 0);
    }
    for (unsigned i = 0; i < 12; i++) {
        CHECK(assets.music[i].count > 0);
    }
    CHECK_EQ_INT(assets.blank.count, 48);
    CHECK_EQ_INT(assets.music_blank.count, 26);
    Scripts_FreeStageTitles(&assets);
    Scripts_FreeStageTitles(&assets);
    CHECK_EQ_INT(owned.live_blocks, 0);
    CHECK_EQ_INT(owned.size_errors, 0);
}
