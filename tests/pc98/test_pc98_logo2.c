#include "tests/test.h"

#include "core/vfs.h"
#include "pc98/zun/logo2.h"
#include "pc98/zun/random.h"

#include <string.h>

// Firework banks of 3, 7, 5 and 5 patterns, with no pixels: the logo only
// counts and points at them.
static void M_Assets(ZUN_LOGO2_ASSETS *const assets)
{
    static const int32_t counts[] = { 3, 7, 5, 5 };
    memset(assets, 0, sizeof(*assets));
    for (size_t i = 0; i < 4; i++) {
        assets->fireworks[i].count = counts[i];
    }
}

static ZUN_LOGO2 m_Logo;

static void M_Begin(ZUN_LOGO2_ASSETS *const assets)
{
    M_Assets(assets);
    memset(&m_Logo, 0xff, sizeof(m_Logo));
    ZunLogo2_Init(&m_Logo);
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
}

// A frame with no burst due.
#define M_QUIET_FRAME 1000

TEST(first_burst_lists_twenty_sprites_at_its_center_and_draws_forty_randoms)
{
    ZUN_LOGO2_ASSETS assets;
    M_Begin(&assets);
    uint16_t expected[41];
    for (size_t i = 0; i < 41; i++) {
        expected[i] = Random_U15();
    }
    Random_Reset();
    ZunLogo2_Tick(&m_Logo, &assets, 0);
    CHECK_EQ_INT(Random_U15(), expected[40]);
    CHECK_EQ_INT(m_Logo.sprite_count, 20);
    CHECK_EQ_INT(m_Logo.explosions, 0);
    for (size_t i = 0; i < 20; i++) {
        CHECK(m_Logo.sprites[i].bank == &assets.fireworks[0]);
        CHECK_EQ_INT(m_Logo.sprites[i].pattern, 0);
        CHECK_EQ_INT(m_Logo.sprites[i].x, 172);
        CHECK_EQ_INT(m_Logo.sprites[i].y, 172);
        CHECK_EQ_INT(m_Logo.pyros[i].speed, expected[i * 2] % 224 + 64);
        CHECK_EQ_INT(m_Logo.pyros[i].angle, (uint8_t)expected[i * 2 + 1]);
    }
    CHECK(!m_Logo.pyros[20].alive);
}

TEST(fireworks_burst_at_sixteen_ticks_and_go_out_at_forty)
{
    ZUN_LOGO2_ASSETS assets;
    M_Begin(&assets);
    ZunLogo2_Tick(&m_Logo, &assets, 0);
    for (int32_t tick = 2; tick <= 40; tick++) {
        ZunLogo2_Tick(&m_Logo, &assets, M_QUIET_FRAME);
        CHECK_EQ_INT(m_Logo.explosions, tick == 16 ? 20 : 0);
        CHECK_EQ_INT(m_Logo.sprite_count, tick < 40 ? 20 : 0);
        if (tick == 39) {
            // Age 39 shows pattern 9, the second bank's sixth.
            CHECK(m_Logo.sprites[0].bank == &assets.fireworks[1]);
            CHECK_EQ_INT(m_Logo.sprites[0].pattern, 6);
        }
    }
    for (size_t i = 0; i < ZUN_LOGO2_PYRO_COUNT; i++) {
        CHECK(!m_Logo.pyros[i].alive);
    }
}

TEST(second_burst_counts_patterns_on_into_the_third_bank)
{
    ZUN_LOGO2_ASSETS assets;
    M_Begin(&assets);
    ZunLogo2_Tick(&m_Logo, &assets, 16);
    CHECK_EQ_INT(m_Logo.sprite_count, 20);
    CHECK(m_Logo.sprites[0].bank == &assets.fireworks[2]);
    CHECK_EQ_INT(m_Logo.sprites[0].pattern, 0);
    CHECK_EQ_INT(m_Logo.sprites[0].x, 452);
    CHECK_EQ_INT(m_Logo.sprites[0].y, 212);
}

TEST(missing_background_leaves_the_assets_empty)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    ZUN_LOGO2_ASSETS assets;
    memset(&assets, 0xff, sizeof(assets));
    CHECK(!Result_Ignore(ZunLogo2_Load(files, &g_HeapAllocator, &assets)));
    const uint8_t *const bytes = (const uint8_t *)&assets;
    for (size_t i = 0; i < sizeof(assets); i++) {
        CHECK_EQ_INT(bytes[i], 0);
    }
    Vfs_Destroy(files);
}
