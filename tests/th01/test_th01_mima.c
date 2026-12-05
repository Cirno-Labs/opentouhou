#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/bosses/fights/mima.c"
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
#include "th01/wait.c"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/zun/master_rng.h"
#include "pc98/zun/math16.h"

#include <string.h>

static void M_BossSetup(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    g_BossMima.setup(assets, &ctx);
}

static bool M_BossResumeSetup(
    const MIMA_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    return g_BossMima.resume_setup(assets, &ctx);
}

static bool M_BossUpdate(const MIMA_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    return g_BossMima.update(assets, &ctx);
}

typedef struct {
    MIMA_ASSETS assets;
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
    f->assets.still = (BOS) {
        128,
        160,
        1,
        Arena_AllocZ(arena, 128 * 160),
        Arena_AllocZ(arena, 128 * 160),
    };
    f->assets.animation = (BOS) {
        128,
        64,
        5,
        Arena_AllocZ(arena, 128 * 64 * 5),
        Arena_AllocZ(arena, 128 * 64 * 5),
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
        StageGroup_LoadReader(&reader, 4, a, &f->assets.next_group)));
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
    g_Rng = 0xb10b0000;
    m_Player.invincible = true;
    m_Player.left = 300;
    m_Orb.top = 64;
    m_Orb.previous_top = 64;
    Hud_Load(nullptr, &f->stage, &f->font);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_EASY;
}

TEST(setup_preserves_saved_palette_and_all_sixteen_waits)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    memset(&m_Mima, 0xa5, sizeof(m_Mima));
    g_BossMima.init();
    CHECK(m_Mima.meteor_active);
    CHECK_EQ_INT(m_Mima.spread_interval, 4);
    CHECK_EQ_INT(m_Mima.spread_speed, 8);
    m_Mima.status.frame = 91;
    m_Mima.status.hp = 3;
    m_Mima.still.lock_frame = 2;
    m_Mima.still.previous_top = 27;
    m_Mima.hit.frame = 17;
    m_Mima.pattern_state = 99;
    m_Missiles.slots[0].flag = MISSILE_MOVING;
    m_Missiles.slots[0].previous_top = 36;
    Wait_BeginApplication();
    m_VSync.count1 = 12;
    m_VSync.count2 = 19;
    M_BossSetup(&f.assets, &f.miko);
    CHECK((*g_Boss) == &m_Mima.status);
    const size_t used = arena.used;
    CHECK(!M_BossResumeSetup(&f.assets, &f.miko));
    CHECK_EQ_INT(m_Mima.status.frame, 91);
    CHECK_EQ_INT(m_Mima.status.hp, 3);
    for (int32_t step = 0; step < 16; step++) {
        Wait_VSync();
        if (step == 15) {
            CHECK(M_BossResumeSetup(&f.assets, &f.miko));
        } else {
            CHECK(!M_BossResumeSetup(&f.assets, &f.miko));
            const MIMA frozen = m_Mima;
            CHECK(!M_BossResumeSetup(&f.assets, &f.miko));
            CHECK(memcmp(&m_Mima, &frozen, sizeof(m_Mima)) == 0);
            CHECK_EQ_INT(m_Mima.status.hp, 3);
        }
        CHECK(
            memcmp(&g_Palette.saved, &f.assets.palette, sizeof(PALETTE)) == 0);
        for (int32_t i = 0; i < 16; i++) {
            const int32_t target = f.assets.palette.colors[i][0];
            const int32_t faded = 14 - step;
            CHECK_EQ_INT(
                g_Video->palette[i].red,
                (faded > target ? faded : target) * 17);
        }
    }
    CHECK_EQ_INT(m_Mima.still.left, 256);
    CHECK_EQ_INT(m_Mima.still.top, 64);
    CHECK_EQ_INT(m_Mima.still.previous_top, 27);
    CHECK_EQ_INT(m_Mima.still.lock_frame, 2);
    CHECK_EQ_INT(m_Mima.hit.frame, 17);
    CHECK_EQ_INT(m_Mima.pattern_state, 99);
    CHECK_EQ_INT(m_Mima.status.hp, 12);
    CHECK_EQ_INT(m_Mima.status.frame, 0);
    CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_START);
    CHECK_EQ_INT(m_Health.first_white, 6);
    CHECK_EQ_INT(m_Health.first_redwhite, 2);
    CHECK_EQ_INT(m_Missiles.slots[0].flag, MISSILE_FREE);
    CHECK_EQ_INT(m_Missiles.slots[0].previous_top, 36);
    CHECK_EQ_INT(g_WaitVSync->count1, 28);
    CHECK_EQ_INT(g_WaitVSync->count2, 35);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(assets_require_both_banks_and_the_next_scene)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    CHECK(Result_Ignore(M_ValidateAssets(&f.assets)));
    f.assets.animation.count = 4;
    CHECK(!Result_Ignore(M_ValidateAssets(&f.assets)));
    f.assets.animation.count = 5;
    f.assets.next_group.id = 3;
    CHECK(!Result_Ignore(M_ValidateAssets(&f.assets)));
    Arena_Free(&arena);
}

static void M_SetupFixture(FIXTURE *const f)
{
    g_BossMima.init();
    M_BossSetup(&f->assets, &f->miko);
    while (!M_BossResumeSetup(&f->assets, &f->miko)) {
        Wait_VSync();
    }
}

static void M_Enter(FIXTURE *const f)
{
    for (int32_t edge = 0; edge < 110; edge++) {
        if (M_BossUpdate(&f->assets, &f->miko)) {
            CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_FIRST);
            CHECK_EQ_INT(m_Mima.status.frame, 0);
            return;
        }
        Wait_VSync();
    }
    TEST_FAIL("entrance did not complete");
}

TEST(entrance_preserves_prefix_and_requires_every_delay)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    Wait_BeginApplication();
    M_SetupFixture(&f);
    m_VSync.count1 = 0;
    m_VSync.count2 = g_WaitVSync->count2;
    m_Missiles.slots[0] = (MISSILE) {
        .flag = MISSILE_MOVING,
        .left = 200 * 16,
        .top = 200 * 16,
        .previous_left = -1,
        .velocity = { 16, 0 },
    };
    const size_t used = arena.used;
    CHECK(!M_BossUpdate(&f.assets, &f.miko));
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    CHECK_EQ_INT(m_Mima.status.frame, 1);
    const MIMA frozen = m_Mima;
    const uint32_t frozen_rng = g_Rng;
    CHECK(!M_BossUpdate(&f.assets, &f.miko));
    CHECK(memcmp(&m_Mima, &frozen, sizeof(m_Mima)) == 0);
    CHECK_EQ_INT(g_Rng, frozen_rng);
    for (int32_t edge = 1; edge <= 100; edge++) {
        Wait_VSync();
        const bool done = M_BossUpdate(&f.assets, &f.miko);
        CHECK(done == (edge == 100));
    }
    CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_FIRST);
    CHECK_EQ_INT(m_Mima.status.frame, 0);
    CHECK_EQ_INT(m_Mima.still.left, 256);
    CHECK_EQ_INT(m_Mima.still.top, 120);
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    uint32_t expected = frozen_rng;
    MasterRng_Next(&expected);
    CHECK_EQ_INT(g_Rng, expected);
    CHECK_EQ_INT(m_Mima.hop, 255);
    CHECK_EQ_INT(m_Mima.spread_interval, 4);
    CHECK_EQ_INT(m_Mima.spread_speed, 16);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(all_ranks_complete_eight_patterns_without_allocating)
{
    for (int32_t rank = 0; rank < 4; rank++) {
        ARENA arena;
        Arena_Init(&arena, "mima", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->settings.difficulty = rank;
        Wait_BeginApplication();
        M_SetupFixture(&f);
        M_Enter(&f);
        const size_t used = arena.used;
        uint16_t patterns = 0;
        int32_t loops = 0;
        for (int32_t step = 0; step < 12000 && loops < 2; step++) {
            const int8_t phase = m_Mima.status.phase;
            const int16_t pattern = m_Mima.pattern;
            if ((phase == MIMA_PHASE_FIRST || phase == MIMA_PHASE_SECOND)
                && pattern >= 0 && pattern < 4) {
                patterns |=
                    (uint16_t)(1u
                               << (pattern
                                   + (phase == MIMA_PHASE_SECOND ? 4 : 0)));
            }
            if ((patterns & 15) == 15) {
                m_Mima.status.hp = 6;
            }
            TestSession_Edit()->frame_rand++;
            CHECK(M_BossUpdate(&f.assets, &f.miko));
            if (phase == MIMA_PHASE_SECOND && pattern == 3
                && m_Mima.pattern == 0) {
                loops++;
            }
        }
        CHECK_EQ_INT(patterns, 255);
        CHECK_EQ_INT(loops, 2);
        CHECK_EQ_INT(m_Mima.status.hp, 6);
        CHECK(!m_Mima.finished);
        CHECK(m_Group.active == nullptr);
        CHECK_EQ_INT(arena.used, used);
        Arena_Free(&arena);
    }
}

TEST(real_orb_hits_gate_then_finish_the_fight)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    Wait_BeginApplication();
    M_SetupFixture(&f);
    M_Enter(&f);
    const size_t used = arena.used;
    bool saw_gate = false;
    for (int32_t step = 0; step < 5000 && !m_Mima.defeating; step++) {
        TestSession_Edit()->frame_rand++;
        const bool colliding = step % 50 == 20
            && (m_Mima.status.phase == MIMA_PHASE_SECOND
                || (m_Mima.status.phase == MIMA_PHASE_FIRST
                    && m_Mima.status.hp > 6));
        m_Orb.previous_left =
            colliding ? Math16_Wrap(m_Mima.still.left + 48) : 0;
        m_Orb.previous_top =
            colliding ? Math16_Wrap(m_Mima.still.top + 48) : 64;
        if (m_Mima.status.hp <= 6 && m_Mima.status.phase == MIMA_PHASE_FIRST) {
            saw_gate = true;
        }
        M_BossUpdate(&f.assets, &f.miko);
    }
    CHECK(saw_gate);
    CHECK(m_Mima.defeating);
    CHECK_EQ_INT(m_Mima.status.hp, 0);
    CHECK_EQ_INT(g_Stage->score, 60000);
    const MIMA frozen = m_Mima;
    const uint32_t rng = g_Rng;
    CHECK(!M_BossUpdate(&f.assets, &f.miko));
    CHECK(memcmp(&m_Mima, &frozen, sizeof(m_Mima)) == 0);
    CHECK_EQ_INT(g_Rng, rng);
    for (int32_t edge = 0; edge < 400 && !m_Mima.finished; edge++) {
        Wait_VSync();
        M_BossUpdate(&f.assets, &f.miko);
    }
    CHECK(m_Mima.finished);
    CHECK(g_Stage->cleared);
    CHECK(m_Player.is_hit);
    CHECK(m_Group.active == &f.assets.next_group);
    CHECK_EQ_INT(m_Group.active->id, 4);
    const MIMA finished = m_Mima;
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK(memcmp(&m_Mima, &finished, sizeof(m_Mima)) == 0);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(two_squares_preserve_cloud_spawns_and_laser_slots)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    Wait_BeginApplication();
    M_SetupFixture(&f);
    M_Enter(&f);
    m_Mima.status.phase = MIMA_PHASE_FIRST;
    m_Mima.pattern = 2;
    m_Mima.status.frame = 191;
    m_Mima.squares[2] = (MIMA_SQUARE) { .angle = 32, .radius = 112 };
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    for (int32_t i = 0; i < 8; i++) {
        CHECK(m_Pellets.slots[i].cloud_frame != 0);
    }
    CHECK(!m_Pellets.spawn_with_cloud);
    m_Mima.status.phase = MIMA_PHASE_SECOND;
    m_Mima.pattern = 3;
    m_Mima.status.frame = 180;
    m_Mima.pattern_state = 50;
    m_Mima.laser_x[1] = 200;
    m_Mima.laser_y[1] = 128;
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK(m_Lasers.slots[1].alive);
    CHECK_EQ_INT(m_Lasers.slots[1].origin_left, 200 * 256);
    const SHOOTOUT_LASER first = m_Lasers.slots[1];
    m_Mima.status.frame = 184;
    m_Mima.laser_x[1] = 300;
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK(memcmp(&first, &m_Lasers.slots[1], sizeof(first)) == 0);
    Arena_Free(&arena);
}

TEST(hp_gate_waits_for_pattern_cleanup_and_invincibility)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    Wait_BeginApplication();
    M_SetupFixture(&f);
    M_Enter(&f);
    m_Mima.status.hp = 6;
    m_Mima.pattern = 0;
    m_Mima.status.frame = 360;
    m_Mima.hp_bar_filled = true;
    m_Mima.hit = (BOSS_HIT) { .frame = 0, .invincible = true };
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_FIRST);
    CHECK_EQ_INT(m_Mima.pattern, 99);
    CHECK_EQ_INT(m_Mima.status.frame, 0);
    for (int32_t i = 0; i < 39; i++) {
        CHECK(M_BossUpdate(&f.assets, &f.miko));
        CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_FIRST);
    }
    CHECK(M_BossUpdate(&f.assets, &f.miko));
    CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_SPREAD);
    CHECK_EQ_INT(m_Mima.pattern, 0);
    CHECK_EQ_INT(m_Mima.hit.frame, 0);
    CHECK_EQ_INT(m_Mima.spread_interval, 4);
    CHECK_EQ_INT(m_Mima.spread_speed, 8);
    Arena_Free(&arena);
}

TEST(defeat_keeps_clouds_and_resets_only_five_lasers)
{
    ARENA arena;
    Arena_Init(&arena, "mima", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    Wait_BeginApplication();
    M_SetupFixture(&f);
    M_Enter(&f);
    m_Mima.status.phase = MIMA_PHASE_SECOND;
    m_Mima.pattern = 1;
    m_Mima.status.frame = 0;
    m_Mima.status.hp = 0;
    m_Missiles.slots[0] = (MISSILE) {
        .flag = MISSILE_MOVING,
        .left = 200 * 16,
        .top = 200 * 16,
        .previous_left = -1,
        .previous_top = 88,
        .velocity = { 16, 0 },
    };
    m_Pellets.slots[0] =
        (PELLET) { .moving = true, .left = 200 * 16, .top = 200 * 16 };
    m_Pellets.slots[1].cloud_frame = 10;
    for (int32_t i = 0; i < 10; i++) {
        m_Lasers.slots[i].alive = true;
    }
    CHECK(!M_BossUpdate(&f.assets, &f.miko));
    CHECK(m_Mima.defeating);
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    CHECK_EQ_INT(m_Missiles.slots[0].flag, MISSILE_FREE);
    CHECK(!m_Pellets.slots[0].moving);
    CHECK_EQ_INT(m_Pellets.slots[1].cloud_frame, 10);
    for (int32_t i = 0; i < 10; i++) {
        CHECK(m_Lasers.slots[i].alive == (i >= 5));
    }
    CHECK(!g_Stage->cleared);
    CHECK(m_Group.active == nullptr);
    Arena_Free(&arena);
}

TEST(entrance_reuses_the_live_interrupt_counter)
{
    const int16_t initial[] = { 1, 12 };
    for (int32_t run = 0; run < 2; run++) {
        ARENA arena;
        Arena_Init(&arena, "mima", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        Wait_BeginApplication();
        M_SetupFixture(&f);
        m_VSync.count1 = initial[run];
        m_VSync.count2 = 33;
        int32_t edges = 0;
        while (!M_BossUpdate(&f.assets, &f.miko) && edges < 110) {
            Wait_VSync();
            edges++;
        }
        CHECK_EQ_INT(edges, run == 0 ? 99 : 98);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_WaitVSync->count2, 33 + edges);
        CHECK_EQ_INT(m_Mima.status.phase, MIMA_PHASE_FIRST);
        CHECK_EQ_INT(m_Mima.status.frame, 0);
        Arena_Free(&arena);
    }
}
