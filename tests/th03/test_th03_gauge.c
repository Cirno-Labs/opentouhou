#include "tests/test.h"
#include "th03/charge.h"
#include "th03/display/video.h"
#include "th03/effect_pool.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/player.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static GFX_COLOR m_Colors[16];
static PLAYFIELD_FRAME m_Frame;

static void M_Begin(const uint8_t character, const uint8_t level)
{
    const uint8_t characters[2] = { character, character };
    const uint8_t levels[2] = { level, level };
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 0);
    Player_Init(characters);
    Charge_Init(characters);
    Extra_Init(characters);
    EffectPool_Init();
    BulletPool_Init();
    Random_Reset();
    Random_Seed(0x12345678);
    Random_Fill(RANDOM_FILL_BACKWARD);
    memset(&m_Frame, 0, sizeof(m_Frame));
    m_Frame.speed = 64;
    for (size_t i = 0; i < 16; i++) {
        m_Colors[i] = (GFX_COLOR) {
            .red = (uint8_t)(i * 15 + 7),
            .green = (uint8_t)(i * 15 + 12),
            .blue = (uint8_t)(i * 15 + 17),
        };
    }
    Palette_Init(Video_SetDac);
    Palette_Import(m_Colors);
}

static void M_Update(const uint8_t player)
{
    BulletPool_BeginUpdate();
    Gauge_Update(player, &m_Frame, 8, m_Colors);
    m_Frame.result_frame++;
}

TEST(charge_spending_waits_for_warning_activation)
{
    M_Begin(4, 8);
    CHECK_EQ_INT(Gauge_ReleaseCharge(0, 2048, 4080), 3056);
    CHECK(!Gauge_BlocksTransfer(0));
    CHECK(!Gauge_CheckCombo(0, 65535));
    Gauge_ActivatePending(0);
    CHECK(Gauge_BlocksTransfer(0));
    M_Update(0);
    CHECK_EQ_INT(Gauge_GetExtraPattern(0).type, BULLET_PELLET);
    CHECK_EQ_INT(Gauge_GetExtraPattern(0).count, 8);
    CHECK_EQ_INT(Gauge_ReleaseCharge(1, 3072, 4080), 2032);
    CHECK(!Gauge_BlocksTransfer(1));
    Gauge_ActivatePending(1);
    M_Update(1);
    CHECK_EQ_INT(Gauge_GetExtraPattern(1).type, BULLET_STANDARD);
}

TEST(all_nine_initializers_consume_only_their_own_random_draws)
{
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t p = 0; p < 2; p++) {
            M_Begin(c, 1);
            Gauge_ReleaseCharge(p, 2048, 4080);
            Gauge_ActivatePending(p);
            M_Update(p);
            CHECK_EQ_INT(g_Random->cursor, c == 1 || c == 2 || c == 4 ? 1 : 0);
        }
    }
}

TEST(all_eighteen_patterns_finish_and_restore_only_the_attacked_color)
{
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t p = 0; p < 2; p++) {
            for (uint16_t charged = 2048; charged <= 3072; charged += 1024) {
                M_Begin(c, 16);
                Gauge_ReleaseCharge(p, charged, 4080);
                Gauge_ActivatePending(p);
                Palette_SetColor(p, 77, 88, 99);
                Palette_SetColor(p ^ 1, 120, 0, 120);
                for (size_t i = 0; i < 256; i++) {
                    M_Update(p);
                }
                CHECK(!Gauge_BlocksTransfer(p));
                CHECK_EQ_INT(g_Palette->colors[p][0], 77);
                CHECK_EQ_INT(g_Palette->colors[p][1], 88);
                CHECK_EQ_INT(g_Palette->colors[p][2], 99);
                CHECK_EQ_INT(g_Palette->colors[p ^ 1][0], m_Colors[p ^ 1].red);
                CHECK_EQ_INT(
                    g_Palette->colors[p ^ 1][1], m_Colors[p ^ 1].green);
                CHECK_EQ_INT(g_Palette->colors[p ^ 1][2], m_Colors[p ^ 1].blue);
            }
        }
    }
}

TEST(kotohime_parameters_survive_retry_and_update_on_the_next_attack)
{
    M_Begin(4, 8);
    Gauge_ReleaseCharge(0, 3072, 4080);
    Gauge_ActivatePending(0);
    const bool reverse = (g_Random->ring[g_Random->cursor] & 1) != 0;
    M_Update(0);
    const uint8_t levels[2] = { 1, 1 };
    Gauge_BeginRound(levels, 0);
    CHECK(!Gauge_BlocksTransfer(0));
    EXTRA_PATTERN pattern = Gauge_GetExtraPattern(0);
    CHECK_EQ_INT(pattern.count, 8);
    CHECK_EQ_INT(pattern.type, BULLET_STANDARD);
    CHECK_EQ_INT(pattern.reverse, reverse);
    Gauge_ReleaseCharge(0, 2048, 4080);
    Gauge_ActivatePending(0);
    M_Update(0);
    pattern = Gauge_GetExtraPattern(0);
    CHECK_EQ_INT(pattern.count, 5);
    CHECK_EQ_INT(pattern.type, BULLET_PELLET);
}

TEST(a_full_charge_requests_a_boss_without_running_a_bullet_pattern)
{
    M_Begin(8, 16);
    CHECK_EQ_INT(Gauge_ReleaseCharge(0, 4080, 4080), 1024);
    Gauge_ActivatePending(0);
    M_Update(0);
    CHECK(Gauge_BlocksTransfer(0));
    CHECK_EQ_INT(g_Random->cursor, 0);
}
