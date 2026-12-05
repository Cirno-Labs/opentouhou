#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/bosses/entity.c"
#include "th01/bosses/fights/yuugen_magan.c"
#include "th01/hud_hp.c"
#include "th01/missiles.c"
#include "th01/orb.c"
#include "th01/orb.h"
#include "th01/pellets.c"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/player/player.c"
#include "th01/player/shots.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/shootout_lasers.c"
#include "th01/sound.h"
#include "th01/stage_group.c"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"

#include <string.h>

static void M_BossSetup(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    g_BossYuugenMagan.setup(assets, &ctx);
}

static bool M_BossUpdate(
    const YUUGEN_MAGAN_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    return g_BossYuugenMagan.update(assets, &ctx);
}

typedef struct {
    YUUGEN_MAGAN_ASSETS assets;
    GAME_TEXT_FONT font;
    PTN stage;
    PTN miko;
} FIXTURE;

static void M_InitFixture(FIXTURE *const f, ARENA *const arena)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    const ALLOCATOR *const a = Arena_Allocator(arena);
    Video_Init(a);
    f->assets.eyes = (BOS) {
        64,
        48,
        7,
        Arena_AllocZ(arena, 64 * 48 * 7),
        Arena_AllocZ(arena, 64 * 48 * 7),
    };
    f->assets.missiles =
        (PTN) { .count = 5, .pixels = Arena_AllocZ(arena, 5 * 1024) };
    f->assets.background = (PI_IMAGE) {
        .width = 640,
        .height = 400,
        .has_palette = true,
        .pixels = Arena_AllocZ(arena, VIDEO_PAGE_SIZE),
    };
    uint8_t bytes[22 + 5 * 250] = {};
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(Result_Ignore(
        StageGroup_LoadReader(&reader, 3, a, &f->assets.next_group)));
    Reader_Close(&reader);
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            f->assets.palette.colors[color][component] =
                (int8_t)((color + component * 3) % 16);
        }
    }
}

static void M_Battle(FIXTURE *const f, ARENA *const arena)
{
    M_InitFixture(f, arena);
    const ALLOCATOR *const a = Arena_Allocator(arena);
    Hud_Init(a);
    HudHp_Init(a);
    GAME_TEXT_GLYPH glyphs[10] = {};
    for (uint32_t i = 0; i < 10; i++) {
        glyphs[i].codepoint = 0xff10 + i;
        glyphs[i].width = 16;
        for (int32_t y = 0; y < 16; y++) {
            glyphs[i].rows[y] = (uint16_t)(0x8000u >> ((i + y) % 16));
        }
    }
    CHECK(Result_Ignore(GameText_LoadGlyphs(glyphs, 10, a, &f->font)));
    f->stage = (PTN) { .count = 4, .pixels = Allocator_Alloc(a, 4096) };
    memset(f->stage.pixels, PTN_TRANSPARENT, 4096);
    f->miko = (PTN) { .count = 1, .pixels = Allocator_Alloc(a, 1024) };
    memset(f->miko.pixels, PTN_TRANSPARENT, 1024);
    TestSession_Edit()->lives = 3;
    g_Rng = 0xb10a0000;
    m_Player.invincible = true;
    m_Player.left = 300;
    m_Orb.top = 64;
    m_Orb.previous_top = 64;
    Hud_Load(nullptr, &f->stage, &f->font);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_EASY;
}

static void M_Enter(FIXTURE *const f)
{
    for (int32_t frame = 0; frame < 331; frame++) {
        TestSession_Edit()->frame_rand++;
        CHECK(M_BossUpdate(&f->assets, &f->miko));
    }
    CHECK_EQ_INT(m_YuugenMagan.status.phase, YUUGEN_MAGAN_PHASE_LATERAL);
    CHECK_EQ_INT(m_YuugenMagan.status.frame, 0);
}

TEST(setup_shares_eye_assets_and_retains_static_history)
{
    ARENA arena;
    Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    g_BossYuugenMagan.init();
    m_YuugenMagan.status.frame = 77;
    m_YuugenMagan.status.phase = YUUGEN_MAGAN_PHASE_STAR_ATTACK;
    m_YuugenMagan.pattern_state = 17;
    m_YuugenMagan.subphase = 8;
    m_YuugenMagan.hit = (BOSS_HIT) { 39, true };
    m_YuugenMagan.hp_bar_filled = true;
    m_YuugenMagan.pentagram.angle = 450;
    m_YuugenMagan.pentagram.phase = YUUGEN_MAGAN_STAR_GROWN_SLAM;
    for (int32_t i = 0; i < 5; i++) {
        m_YuugenMagan.eyes[i].lock_frame = (int16_t)(i % 4);
        m_YuugenMagan.eyes[i].previous_left = (int16_t)(i * 11);
        m_Missiles.slots[i].flag = MISSILE_MOVING;
        m_Missiles.slots[i].previous_top = (int16_t)(i * 9);
    }
    memset(g_Video->pages[0], 3, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 5, VIDEO_PAGE_SIZE);
    const size_t used = arena.used;
    M_BossSetup(&f.assets, &f.miko);
    CHECK((*g_Boss) == &m_YuugenMagan.status);
    CHECK_EQ_INT(arena.used, used);
    CHECK_EQ_INT(m_YuugenMagan.status.hp, 16);
    CHECK_EQ_INT(m_YuugenMagan.status.phase, YUUGEN_MAGAN_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_YuugenMagan.status.frame, 0);
    CHECK_EQ_INT(m_YuugenMagan.hit.frame, 39);
    CHECK(m_YuugenMagan.hit.invincible);
    CHECK(m_YuugenMagan.hp_bar_filled);
    CHECK_EQ_INT(m_YuugenMagan.pattern_state, 17);
    CHECK_EQ_INT(m_YuugenMagan.subphase, 8);
    CHECK_EQ_INT(m_YuugenMagan.pentagram.angle, 450);
    CHECK_EQ_INT(m_Health.first_white, 12);
    CHECK_EQ_INT(m_Health.first_redwhite, 8);
    CHECK(m_Sprites.entities[0] == &f.assets.eyes);
    const int16_t left[] = { 64, 512, 192, 384, 288 };
    const int16_t top[] = { 128, 128, 176, 176, 64 };
    for (int32_t i = 0; i < 5; i++) {
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].left, left[i]);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].top, top[i]);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].sprites.slot, 0);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].sprites.width_bytes, 8);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].sprites.height, 48);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].image, 0);
        CHECK(m_YuugenMagan.eyes[i].orb_inactive);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].lock_frame, i % 4);
        CHECK_EQ_INT(m_YuugenMagan.eyes[i].previous_left, i * 11);
        CHECK_EQ_INT(m_Missiles.slots[i].flag, MISSILE_FREE);
        CHECK_EQ_INT(m_Missiles.slots[i].previous_top, i * 9);
    }
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(g_Video->pages[1][0], 5);
    Arena_Free(&arena);
}

TEST(asset_validation_rejects_missing_live_storage)
{
    ARENA arena;
    Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    CHECK(Result_Ignore(M_ValidateAssets(&f.assets)));
    YUUGEN_MAGAN_ASSETS a = f.assets;
    a.eyes.count = 6;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    a = f.assets;
    a.next_group.id = 2;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    a = f.assets;
    a.missiles.count = 4;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    Arena_Free(&arena);
}

TEST(ordinary_entrance_preserves_world_and_rank_fire)
{
    for (int32_t rank = 0; rank < 4; rank++) {
        ARENA arena;
        Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->settings.difficulty = rank;
        g_BossYuugenMagan.init();
        M_BossSetup(&f.assets, &f.miko);
        const size_t used = arena.used;
        Wait_BeginApplication();
        const ORB orb = m_Orb;
        M_Enter(&f);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK(memcmp(&orb, &m_Orb, sizeof(orb)) == 0);
        CHECK(!m_Player.is_hit);
        CHECK_EQ_INT(g_Stage->score, 0);
        CHECK_EQ_INT(arena.used, used);
        CHECK_EQ_INT(
            m_YuugenMagan.pattern_interval,
            rank == 0 //
                ? 350
                : rank == 1 //
                    ? 300
                    : rank == 2 //
                        ? 200
                        : 130);
        int32_t count = 0;
        for (int32_t i = 0; i < PELLETS_COUNT; i++) {
            count += m_Pellets.slots[i].moving;
        }
        CHECK_EQ_INT(count, rank == 2 ? 15 : rank == 3 ? 25 : 0);
        CHECK_EQ_INT(m_YuugenMagan.eyes[0].image, 4);
        CHECK_EQ_INT(m_YuugenMagan.eyes[1].image, 3);
        CHECK(!m_YuugenMagan.eyes[0].orb_inactive);
        CHECK(m_YuugenMagan.eyes[4].orb_inactive);
        Arena_Free(&arena);
    }
}

TEST(full_rank_fights_run_patterns_and_both_star_cycles)
{
    for (int32_t rank = 0; rank < 4; rank++) {
        ARENA arena;
        Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->settings.difficulty = rank;
        g_BossYuugenMagan.init();
        M_BossSetup(&f.assets, &f.miko);
        Wait_BeginApplication();
        const size_t used = arena.used;
        uint16_t phases = 0;
        uint16_t star_phases = 0;
        int32_t loops = 0;
        int16_t previous_star_phase = -1;
        for (int32_t frame = 0; frame < 18000 && loops < 2; frame++) {
            m_Player.left = (int16_t)(40 + (frame * 7) % 550);
            TestSession_Edit()->frame_rand++;
            phases |= (uint16_t)(1u << m_YuugenMagan.status.phase);
            if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_ATTACK) {
                star_phases |= (uint16_t)(1u << m_YuugenMagan.pentagram.phase);
            }
            const int8_t previous = m_YuugenMagan.status.phase;
            if (m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_STAR_ATTACK) {
                previous_star_phase = m_YuugenMagan.pentagram.phase;
            }
            CHECK(M_BossUpdate(&f.assets, &f.miko));
            if (previous == YUUGEN_MAGAN_PHASE_STAR_ATTACK
                && m_YuugenMagan.status.phase == YUUGEN_MAGAN_PHASE_TO_STAR) {
                CHECK_EQ_INT(
                    m_YuugenMagan.pentagram.phase,
                    loops == 0 //
                        ? YUUGEN_MAGAN_STAR_RETURN
                        : YUUGEN_MAGAN_STAR_WAIT);
                CHECK_EQ_INT(previous_star_phase, loops == 0 ? 6 : 9);
                loops++;
            }
        }
        CHECK_EQ_INT(phases, 0x3fff);
        CHECK_EQ_INT(star_phases, 0x3ff);
        CHECK_EQ_INT(loops, 2);
        CHECK_EQ_INT(m_YuugenMagan.status.hp, 16);
        CHECK_EQ_INT(arena.used, used);
        CHECK(g_Rng != 0xb10a0000);
        CHECK(!m_YuugenMagan.finished);
        CHECK(m_Group.active == nullptr);
        Arena_Free(&arena);
    }
}

TEST(missile_variation_consumes_rng_with_a_full_pool)
{
    ARENA arena;
    Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossYuugenMagan.init();
    M_BossSetup(&f.assets, &f.miko);
    m_YuugenMagan.status.phase = YUUGEN_MAGAN_PHASE_MISSILES;
    m_YuugenMagan.status.frame = 99;
    for (int32_t i = 0; i < MISSILES_COUNT; i++) {
        m_Missiles.slots[i] = (MISSILE) {
            .left = 200 * 16,
            .top = 200 * 16,
            .previous_left = -1,
            .flag = MISSILE_MOVING,
        };
    }
    uint32_t expected = g_Rng;
    const int16_t variation = (int16_t)(MasterRng_Next(&expected) % 3);
    Wait_BeginApplication();
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK_EQ_INT(m_YuugenMagan.subphase, variation * 4 + 1);
    CHECK_EQ_INT(g_Rng, expected);
    m_YuugenMagan.status.frame = 103;
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    for (int32_t i = 0; i < MISSILES_COUNT; i++) {
        CHECK_EQ_INT(m_Missiles.slots[i].left, 200 * 16);
        CHECK_EQ_INT(m_Missiles.slots[i].top, 200 * 16);
    }
    CHECK_EQ_INT(g_Rng, expected);
    Arena_Free(&arena);
}

TEST(defeat_suspends_prefix_and_activates_the_real_scene)
{
    for (int32_t variant = 0; variant < 3; variant++) {
        const int32_t phase = variant == 0 //
            ? YUUGEN_MAGAN_PHASE_STAR_SPAWN
            : YUUGEN_MAGAN_PHASE_STAR_ATTACK;
        ARENA arena;
        Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossYuugenMagan.init();
        M_BossSetup(&f.assets, &f.miko);
        m_YuugenMagan.status.phase = (int8_t)phase;
        m_YuugenMagan.status.hp = 0;
        m_YuugenMagan.pattern_interval = 24;
        m_YuugenMagan.iterations = 1;
        if (variant == 2) {
            m_YuugenMagan.pentagram.phase = YUUGEN_MAGAN_STAR_SLAM;
            m_YuugenMagan.pentagram.center.y = 420;
            m_YuugenMagan.status.frame = 3;
        }
        m_Missiles.slots[0] = (MISSILE) {
            .flag = MISSILE_MOVING,
            .left = 200 * 16,
            .top = 200 * 16,
            .previous_left = -1,
            .velocity = { 16, 0 },
        };
        m_Pellets.slots[0] =
            (PELLET) { .moving = true, .left = 200 * 16, .top = 200 * 16 };
        m_Pellets.slots[1].cloud_frame = 10;
        m_Lasers.slots[6].alive = true;
        Wait_BeginApplication();
        CHECK(!M_BossUpdate(&f.assets, &f.miko));
        CHECK(m_YuugenMagan.defeating);
        CHECK(!g_Stage->cleared);
        CHECK(m_Group.active == nullptr);
        CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
        CHECK_EQ_INT(
            m_Missiles.slots[0].flag,
            phase == YUUGEN_MAGAN_PHASE_STAR_ATTACK //
                ? MISSILE_FREE
                : MISSILE_MOVING);
        CHECK(!m_Pellets.slots[0].moving);
        CHECK_EQ_INT(m_Pellets.slots[1].cloud_frame, 10);
        CHECK(m_Lasers.slots[6].alive);
        const YUUGEN_MAGAN frozen = m_YuugenMagan;
        CHECK(!M_BossUpdate(&f.assets, &f.miko));
        CHECK(memcmp(&m_YuugenMagan, &frozen, sizeof(m_YuugenMagan)) == 0);
        const size_t used = arena.used;
        for (int32_t frame = 0; frame < 400 && !m_YuugenMagan.finished;
             frame++) {
            Wait_VSync();
            M_BossUpdate(&f.assets, &f.miko);
        }
        CHECK(m_YuugenMagan.finished);
        CHECK(g_Stage->cleared);
        CHECK(m_Player.is_hit);
        CHECK(m_Group.active == &f.assets.next_group);
        CHECK_EQ_INT(m_Group.active->id, 3);
        CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
        CHECK_EQ_INT(arena.used, used);
        const YUUGEN_MAGAN finished = m_YuugenMagan;
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK(memcmp(&m_YuugenMagan, &finished, sizeof(m_YuugenMagan)) == 0);
        Arena_Free(&arena);
    }
}

TEST(real_orb_hits_score_and_cross_every_hp_gate)
{
    const int8_t phases[] = {
        YUUGEN_MAGAN_PHASE_LATERAL, YUUGEN_MAGAN_PHASE_MISSILES,
        YUUGEN_MAGAN_PHASE_SPRAY,   YUUGEN_MAGAN_PHASE_MISSILES_CLOCK,
        YUUGEN_MAGAN_PHASE_LASERS,
    };
    const int16_t hp[] = { 16, 13, 11, 9, 3 };
    for (int32_t i = 0; i < 5; i++) {
        ARENA arena;
        Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossYuugenMagan.init();
        M_BossSetup(&f.assets, &f.miko);
        m_YuugenMagan.status.phase = phases[i];
        m_YuugenMagan.status.hp = hp[i];
        m_YuugenMagan.pattern_interval = 24;
        m_YuugenMagan.eyes[0].image = 3;
        m_YuugenMagan.eyes[0].orb_inactive = false;
        m_Orb.previous_left = 88;
        m_Orb.previous_top = 148;
        m_Orb.velocity_x = ORB_X_LEFT_4;
        Wait_BeginApplication();
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK_EQ_INT(m_YuugenMagan.status.hp, hp[i] - 1);
        CHECK_EQ_INT(m_YuugenMagan.status.phase, phases[i] + 1);
        CHECK_EQ_INT(g_Stage->score, 5000);
        CHECK_EQ_INT(m_Orb.velocity_x, ORB_X_RIGHT_4);
        CHECK(m_YuugenMagan.hit.invincible);
        CHECK_EQ_INT(m_YuugenMagan.status.frame, 0);
        CHECK_EQ_INT(m_YuugenMagan.hit.frame, 0);
        const int16_t old_hp = m_YuugenMagan.status.hp;
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK_EQ_INT(m_YuugenMagan.status.hp, old_hp);
        CHECK_EQ_INT(g_Stage->score, 5000);
        Arena_Free(&arena);
    }
}

TEST(entrance_white_lines_keep_asymmetric_lethal_bounds)
{
    const int16_t positions[] = { 70, 90, 550, 560 };
    for (int32_t i = 0; i < 4; i++) {
        ARENA arena;
        Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossYuugenMagan.init();
        M_BossSetup(&f.assets, &f.miko);
        m_YuugenMagan.status.frame = 160;
        m_YuugenMagan.hp_bar_filled = true;
        m_Player.invincible = false;
        m_Player.left = positions[i];
        Wait_BeginApplication();
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK_EQ_INT(m_Player.is_hit, i == 0 || i == 2);
        CHECK_EQ_INT(Th01Test_Pixel(0, 92, 156), 7);
        CHECK_EQ_INT(Th01Test_Pixel(0, 540, 398), 7);
        CHECK_EQ_INT(Th01Test_Pixel(0, 540, 399), 0);
        m_Player.invincible = true;
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK(!m_Player.is_hit);
        Arena_Free(&arena);
    }
}

TEST(palette_recolor_keeps_signed_overflow_and_dac_clamp)
{
    ARENA arena;
    Arena_Init(&arena, "yuugen_magan", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossYuugenMagan.init();
    M_BossSetup(&f.assets, &f.miko);
    m_YuugenMagan.status.phase = YUUGEN_MAGAN_PHASE_STAR_RISE;
    m_YuugenMagan.pentagram.center = (MATH16_VECTOR) { 316, 240 };
    m_YuugenMagan.pentagram.radius = 64;
    g_StagePalette.colors[15][0] = 126;
    g_StagePalette.colors[15][1] = 0;
    g_StagePalette.colors[15][2] = 5;
    Palette_Set(&g_Palette, &g_StagePalette);
    Wait_BeginApplication();
    for (int32_t i = 0; i < 70; i++) {
        CHECK(M_BossUpdate(&f.assets, &f.miko));
    }
    CHECK_EQ_INT(g_StagePalette.colors[15][0], -67);
    CHECK_EQ_INT(g_Palette.saved.colors[15][0], 0);
    CHECK_EQ_INT(g_Palette.saved.colors[15][2], 5);
    CHECK_EQ_INT(m_YuugenMagan.status.phase, YUUGEN_MAGAN_PHASE_STAR_ATTACK);
    CHECK_EQ_INT(m_YuugenMagan.pentagram.center.y, 189);
    CHECK_EQ_INT(m_YuugenMagan.pentagram.angle, 0);
    CHECK_EQ_INT(m_YuugenMagan.pattern_interval, 0);
    Arena_Free(&arena);
}
