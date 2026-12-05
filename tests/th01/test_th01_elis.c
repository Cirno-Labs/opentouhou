#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/bosses/entity.c"
#include "th01/bosses/fights/elis.c"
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

#include <string.h>

static void M_BossSetup(const ELIS_ASSETS *const assets, const PTN *const miko)
{
    const BOSS_CONTEXT ctx = { .miko = miko };
    g_BossElis.setup(assets, &ctx);
}

static bool M_BossUpdate(
    const ELIS_ASSETS *const assets, const PTN *const miko,
    const uint64_t host_tick)
{
    const BOSS_CONTEXT ctx = { .miko = miko, .host_tick = host_tick };
    return g_BossElis.update(assets, &ctx);
}

typedef struct {
    ELIS_ASSETS assets;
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
    f->assets.girl = (BOS) {
        128,
        96,
        6,
        Arena_AllocZ(arena, 128 * 96 * 6),
        Arena_AllocZ(arena, 128 * 96 * 6),
    };
    f->assets.attack = (BOS) {
        128,
        96,
        3,
        Arena_AllocZ(arena, 128 * 96 * 3),
        Arena_AllocZ(arena, 128 * 96 * 3),
    };
    f->assets.bat = (BOS) {
        48,
        32,
        3,
        Arena_AllocZ(arena, 48 * 32 * 3),
        Arena_AllocZ(arena, 48 * 32 * 3),
    };
    f->assets.spheres = (GRC) { 32, 32, 6, Arena_AllocZ(arena, 32 * 32 * 6) };
    f->assets.star = Arena_AllocZ(arena, 8);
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
        StageGroup_LoadReader(&reader, 5, a, &f->assets.next_group)));
    Reader_Close(&reader);
    TestSession_Edit()->frame_rand = 0x12345678;
}

TEST(setup_reseeds_without_resetting_actor_or_missile_history)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    m_Elis.hit = (BOSS_HIT) { 27, true };
    m_Elis.pattern_state = 37;
    m_Elis.girl.image = 4;
    m_Elis.attack.orb_hitbox = (BOSS_BOUNDS) { 1, 2, 3, 4 };
    m_Elis.bat.lock_frame = 7;
    m_Elis.girl.previous_left = 199;
    m_Elis.girl.orb_inactive = true;
    m_Elis.missile_rifts.x[0] = 88;
    m_Missiles.slots[0].flag = MISSILE_MOVING;
    m_Missiles.slots[0].left = 300;
    const MISSILES missiles = m_Missiles;
    const PALETTE saved = g_Palette.saved;
    const size_t used = arena.used;
    M_BossSetup(&f.assets, &f.miko);
    CHECK((*g_Boss) == &m_Elis.status);
    CHECK_EQ_INT(arena.used, used);
    CHECK_EQ_INT(m_Elis.status.hp, 14);
    CHECK_EQ_INT(m_Elis.status.phase, ELIS_PHASE_ENTRANCE);
    CHECK_EQ_INT(m_Elis.status.frame, 0);
    CHECK_EQ_INT(m_Health.first_white, 10);
    CHECK_EQ_INT(m_Health.first_redwhite, 6);
    CHECK_EQ_INT(g_Rng, 0x12345678);
    CHECK(m_Pellets.interlace);
    CHECK(memcmp(&m_Missiles, &missiles, sizeof(missiles)) == 0);
    CHECK(memcmp(&g_Palette.saved, &saved, sizeof(saved)) == 0);
    CHECK_EQ_INT(m_Elis.girl.left, 256);
    CHECK_EQ_INT(m_Elis.girl.top, 96);
    CHECK_EQ_INT(m_Elis.attack.left, 256);
    CHECK_EQ_INT(m_Elis.bat.top, 96);
    CHECK_EQ_INT(m_Elis.girl.image, 4);
    CHECK_EQ_INT(m_Elis.girl.previous_left, 199);
    CHECK(m_Elis.girl.orb_inactive);
    CHECK_EQ_INT(m_Elis.bat.lock_frame, 7);
    CHECK_EQ_INT(m_Elis.hit.frame, 27);
    CHECK(m_Elis.hit.invincible);
    CHECK_EQ_INT(m_Elis.pattern_state, 37);
    CHECK_EQ_INT(m_Elis.missile_rifts.x[0], 88);
    CHECK_EQ_INT(m_Elis.girl.orb_hitbox.left, 32);
    CHECK_EQ_INT(m_Elis.girl.orb_hitbox.right, 96);
    CHECK_EQ_INT(m_Elis.girl.orb_hitbox.top, 12);
    CHECK_EQ_INT(m_Elis.girl.orb_hitbox.bottom, 64);
    CHECK_EQ_INT(m_Elis.bat.orb_hitbox.left, 8);
    CHECK_EQ_INT(m_Elis.bat.orb_hitbox.right, 40);
    CHECK_EQ_INT(m_Elis.bat.orb_hitbox.top, 8);
    CHECK_EQ_INT(m_Elis.bat.orb_hitbox.bottom, 24);
    CHECK_EQ_INT(m_Elis.attack.orb_hitbox.left, 1);
    CHECK_EQ_INT(m_Elis.attack.orb_hitbox.bottom, 4);
    CHECK(m_Sprites.entities[0] == &f.assets.girl);
    CHECK(m_Sprites.entities[1] == &f.assets.attack);
    CHECK(m_Sprites.entities[2] == &f.assets.bat);
    const PALETTE black = {};
    CHECK(memcmp(&m_Elis.post_defeat, &black, sizeof(black)) == 0);
    Arena_Free(&arena);
}

TEST(asset_validation_requires_all_live_banks_and_next_scene)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    CHECK(Result_Ignore(M_ValidateAssets(&f.assets)));
    ELIS_ASSETS bad = f.assets;
    bad.girl.count = 5;
    CHECK(!Result_Ignore(M_ValidateAssets(&bad)));
    bad = f.assets;
    bad.star = nullptr;
    CHECK(!Result_Ignore(M_ValidateAssets(&bad)));
    bad = f.assets;
    bad.spheres.count = 5;
    CHECK(!Result_Ignore(M_ValidateAssets(&bad)));
    bad = f.assets;
    bad.next_group.id = 6;
    CHECK(!Result_Ignore(M_ValidateAssets(&bad)));
    Arena_Free(&arena);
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
    g_Rng = 0xb15a0000;
    m_Player.invincible = true;
    m_Player.left = 300;
    m_Orb.top = 64;
    m_Orb.previous_top = 64;
    Hud_Load(nullptr, &f->stage, &f->font);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_EASY;
}

static void M_Run(FIXTURE *const f, uint64_t *const tick)
{
    int32_t polls = 0;
    while (!M_BossUpdate(&f->assets, &f->miko, *tick)) {
        CHECK(polls++ < 2000);
        if (polls >= 2000) {
            break;
        }
        (*tick)++;
        Wait_VSync();
    }
}

TEST(entrance_waits_preserve_prefix_once_and_source_counter_history)
{
    const int16_t initial[] = { 0, 1, 12 };
    const int16_t expected[] = { 799, 798, 789 };
    for (int32_t i = 0; i < 3; i++) {
        ARENA arena;
        Arena_Init(&arena, "elis", 4 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossElis.init();
        memset(m_Elis.background, 0, 128 * 96);
        M_BossSetup(&f.assets, &f.miko);
        m_Missiles.slots[0] = (MISSILE) {
            .left = 200 * 16,
            .top = 200 * 16,
            .previous_left = -1,
            .velocity = { 16, 0 },
            .flag = MISSILE_MOVING,
        };
        Wait_BeginApplication();
        m_VSync.count1 = initial[i];
        m_VSync.count2 = 9;
        uint64_t tick = 0;
        CHECK(!M_BossUpdate(&f.assets, &f.miko, tick));
        CHECK(m_Elis.entrance_active);
        CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
        const ELIS frozen = m_Elis;
        const uint32_t rng = g_Rng;
        CHECK(!M_BossUpdate(&f.assets, &f.miko, tick));
        CHECK(memcmp(&m_Elis, &frozen, sizeof(m_Elis)) == 0);
        CHECK_EQ_INT(g_Rng, rng);
        const size_t used = arena.used;
        M_Run(&f, &tick);
        CHECK_EQ_INT(tick, expected[i]);
        CHECK_EQ_INT(g_WaitVSync->count2, 9 + expected[i]);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(m_Elis.status.phase, ELIS_PHASE_PATTERNS_1);
        CHECK_EQ_INT(m_Elis.status.frame, 0);
        CHECK_EQ_INT(m_Elis.hit.frame, 0);
        CHECK_EQ_INT(m_Elis.pattern, 1);
        CHECK(!m_Elis.entrance_active);
        CHECK(!m_Elis.girl.orb_inactive);
        CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
        CHECK_EQ_INT(arena.used, used);
        Arena_Free(&arena);
    }
}

TEST(raw_scroll_wait_freezes_then_runs_only_the_remaining_call)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 4 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    M_BossSetup(&f.assets, &f.miko);
    m_Elis.status.phase = ELIS_PHASE_TRANSFORM;
    m_Elis.status.frame = 19;
    m_Elis.teleport_done = true;
    m_Elis.hit.frame = 17;
    Wait_BeginApplication();
    m_VSync.count1 = 12;
    m_VSync.count2 = 25;
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 0));
    CHECK_EQ_INT(m_Elis.wait.kind, WAIT_SCROLL);
    CHECK_EQ_INT(m_Elis.status.frame, 20);
    const ELIS frozen = m_Elis;
    const uint32_t rng = g_Rng;
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 0));
    CHECK(memcmp(&m_Elis, &frozen, sizeof(m_Elis)) == 0);
    CHECK_EQ_INT(g_Rng, rng);
    Wait_VSync();
    CHECK(M_BossUpdate(&f.assets, &f.miko, 1));
    CHECK_EQ_INT(m_Elis.status.phase, ELIS_PHASE_TRANSFORM);
    CHECK_EQ_INT(m_Elis.pattern, 0);
    CHECK_EQ_INT(m_Elis.status.frame, 20);
    CHECK_EQ_INT(m_Elis.hit.frame, 17);
    CHECK_EQ_INT(g_WaitVSync->count1, 13);
    CHECK_EQ_INT(g_WaitVSync->count2, 26);
    CHECK_EQ_INT(g_Video->scroll_top, 0);
    Arena_Free(&arena);
}

TEST(safety_circle_delays_hit_and_preserves_later_source_effects)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 4 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    M_BossSetup(&f.assets, &f.miko);
    m_Elis.status.phase = ELIS_PHASE_FORMS;
    m_Elis.form = ELIS_FORM_GIRL;
    m_Elis.status.frame = 140;
    m_Elis.girl_pattern = 2;
    m_Elis.girl_subphase = 1;
    m_Elis.pattern_state = 2;
    m_Elis.safety_circle = (ELIS_CIRCLE) { 64, 1 };
    m_Elis.safety_left = 200;
    m_Player.left = 400;
    m_Player.invincible = false;
    Wait_BeginApplication();
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 100));
    CHECK_EQ_INT(m_Elis.wait.kind, WAIT_TICKS);
    CHECK_EQ_INT(m_Elis.safety_circle.frame, 2);
    CHECK(!m_Player.is_hit);
    const ELIS frozen = m_Elis;
    const uint32_t rng = g_Rng;
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 105));
    CHECK(memcmp(&m_Elis, &frozen, sizeof(m_Elis)) == 0);
    CHECK_EQ_INT(g_Rng, rng);
    CHECK(!m_Player.is_hit);
    CHECK(M_BossUpdate(&f.assets, &f.miko, 106));
    CHECK(m_Player.is_hit);
    CHECK_EQ_INT(m_Elis.safety_circle.frame, 200);
    CHECK_EQ_INT(m_Elis.status.frame, 141);
    CHECK(m_Pellets.slots[0].moving);
    CHECK_EQ_INT(m_Elis.girl_subphase, 1);
    CHECK_EQ_INT(m_Elis.phase5_subphase, 0);
    Arena_Free(&arena);
}

TEST(real_orb_battle_visits_every_form_and_pattern_then_defeats)
{
    for (int32_t rank = 0; rank < 4; rank++) {
        ARENA arena;
        Arena_Init(&arena, "elis", 4 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->frame_rand = 0xb15f0000u + (uint32_t)rank;
        g_BossElis.init();
        memset(m_Elis.background, 0, 128 * 96);
        M_BossSetup(&f.assets, &f.miko);
        Wait_BeginApplication();
        uint64_t tick = 0;
        M_Run(&f, &tick);
        const size_t used = arena.used;
        uint32_t phase1 = 0;
        uint32_t phase3 = 0;
        uint32_t girl = 0;
        uint32_t bat = 0;
        int32_t p1ticks = 0;
        int32_t p3ticks = 0;
        for (int32_t step = 1; step < 40000 && !m_Elis.finished; step++) {
            TestSession_Edit()->frame_rand = (uint32_t)step;
            if (m_Elis.status.phase == ELIS_PHASE_PATTERNS_1) {
                p1ticks++;
                if (m_Elis.pattern > 0 && m_Elis.pattern <= 3) {
                    phase1 |= 1u << m_Elis.pattern;
                }
            }
            if (m_Elis.status.phase == ELIS_PHASE_PATTERNS_2) {
                p3ticks++;
                if (m_Elis.pattern > 0 && m_Elis.pattern <= 3
                    && m_Elis.phase3_pattern != 0) {
                    phase3 |= 1u << m_Elis.pattern;
                }
            }
            if (m_Elis.status.phase == ELIS_PHASE_FORMS) {
                if (m_Elis.form == ELIS_FORM_GIRL && m_Elis.girl_pattern > 0
                    && m_Elis.girl_pattern <= 3) {
                    girl |= 1u << m_Elis.girl_pattern;
                }
                if (m_Elis.form == ELIS_FORM_BAT && m_Elis.bat_pattern > 0
                    && m_Elis.bat_pattern <= 4) {
                    bat |= 1u << m_Elis.bat_pattern;
                }
            }
            int16_t target = m_Elis.status.hp;
            if (m_Elis.status.phase == ELIS_PHASE_PATTERNS_1 && phase1 == 14
                && p1ticks > 2500) {
                target = 10;
            } else if (
                m_Elis.status.phase == ELIS_PHASE_PATTERNS_2 && phase3 == 14
                && p3ticks > 2000) {
                target = 6;
            } else if (
                m_Elis.status.phase == ELIS_PHASE_FORMS && girl == 14
                && bat == 30) {
                target = 0;
            }
            const BOSS_ENTITY *const e =
                m_Elis.form == ELIS_FORM_GIRL ? &m_Elis.girl : &m_Elis.bat;
            const bool hit = m_Elis.status.hp > target && step % 50 == 20;
            m_Orb.previous_left = hit ? e->left + (m_Elis.form ? 16 : 48) : 0;
            m_Orb.previous_top = hit ? e->top + 24 : 399;
            M_Run(&f, &tick);
            Wait_VSync();
            tick++;
        }
        CHECK_EQ_INT(phase1, 14);
        CHECK_EQ_INT(phase3, 14);
        CHECK_EQ_INT(girl, 14);
        CHECK_EQ_INT(bat, 30);
        CHECK(m_Elis.finished);
        CHECK_EQ_INT(m_Elis.status.hp, 0);
        CHECK_EQ_INT(g_Stage->score, 98000);
        CHECK(g_Stage->cleared);
        CHECK(m_Player.is_hit);
        CHECK(m_Group.active == &f.assets.next_group);
        CHECK_EQ_INT(m_Group.active->id, 5);
        CHECK_EQ_INT(arena.used, used);
        const ELIS done = m_Elis;
        CHECK(M_BossUpdate(&f.assets, &f.miko, tick));
        CHECK(memcmp(&m_Elis, &done, sizeof(m_Elis)) == 0);
        Arena_Free(&arena);
    }
}

TEST(safety_hit_tail_stacks_real_defeat_without_repeating_the_prefix)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 4 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    M_BossSetup(&f.assets, &f.miko);
    m_Elis.status.phase = ELIS_PHASE_FORMS;
    m_Elis.status.hp = 1;
    m_Elis.status.frame = 140;
    m_Elis.form = ELIS_FORM_GIRL;
    m_Elis.girl_pattern = 2;
    m_Elis.girl_subphase = 1;
    m_Elis.pattern_state = 2;
    m_Elis.safety_circle = (ELIS_CIRCLE) { 64, 1 };
    m_Elis.safety_left = 200;
    m_Player.left = 400;
    m_Player.invincible = false;
    m_Orb.previous_left = m_Elis.girl.left + 48;
    m_Orb.previous_top = m_Elis.girl.top + 24;
    m_Missiles.slots[0] = (MISSILE) {
        .left = 200 * 16,
        .top = 200 * 16,
        .previous_left = -1,
        .velocity = { 16, 0 },
        .flag = MISSILE_MOVING,
    };
    m_Pellets.slots[1].cloud_frame = 10;
    for (int32_t i = 0; i < 10; i++) {
        m_Lasers.slots[i].alive = true;
    }
    Wait_BeginApplication();
    const uint32_t rng = g_Rng;
    const size_t used = arena.used;
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 100));
    CHECK_EQ_INT(m_Elis.wait.kind, WAIT_TICKS);
    CHECK(!m_Player.is_hit);
    CHECK(!g_Stage->cleared);
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 105));
    CHECK(!m_Player.is_hit);
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 106));
    CHECK(m_Elis.defeating);
    CHECK_EQ_INT(m_Elis.status.hp, 0);
    CHECK(m_Player.is_hit);
    CHECK(!g_Stage->cleared);
    CHECK(m_Group.active == nullptr);
    CHECK_EQ_INT(g_Stage->score, 7000);
    CHECK_EQ_INT(g_Rng, rng);
    CHECK_EQ_INT(m_Missiles.slots[0].flag, MISSILE_FREE);
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    CHECK_EQ_INT(m_Pellets.slots[1].cloud_frame, 10);
    for (int32_t i = 0; i < 10; i++) {
        CHECK(!m_Lasers.slots[i].alive);
    }
    const ELIS frozen = m_Elis;
    CHECK(!M_BossUpdate(&f.assets, &f.miko, 106));
    CHECK(memcmp(&m_Elis, &frozen, sizeof(m_Elis)) == 0);
    uint64_t tick = 106;
    M_Run(&f, &tick);
    CHECK(m_Elis.finished);
    CHECK(g_Stage->cleared);
    CHECK(m_Group.active == &f.assets.next_group);
    CHECK_EQ_INT(m_Missiles.slots[0].left, 201 * 16);
    CHECK_EQ_INT(g_Rng, rng);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(phase_hp_gate_waits_for_teleport_and_preserves_unused_rng_draws)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 4 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    M_BossSetup(&f.assets, &f.miko);
    m_Elis.status.phase = ELIS_PHASE_PATTERNS_1;
    m_Elis.status.hp = 10;
    m_Elis.pattern = 0;
    m_Elis.status.frame = 79;
    m_Elis.hp_bar_filled = true;
    uint32_t expected = g_Rng;
    for (int32_t i = 0; i < 12; i++) {
        MasterRng_Next(&expected);
    }
    Wait_BeginApplication();
    CHECK(M_BossUpdate(&f.assets, &f.miko, 0));
    CHECK_EQ_INT(m_Elis.status.phase, ELIS_PHASE_PATTERNS_1);
    CHECK_EQ_INT(m_Elis.status.frame, 80);
    CHECK(!m_Elis.teleport_done);
    CHECK_EQ_INT(g_Rng, expected);
    MasterRng_Next(&expected);
    MasterRng_Next(&expected);
    CHECK(M_BossUpdate(&f.assets, &f.miko, 1));
    CHECK_EQ_INT(m_Elis.status.phase, ELIS_PHASE_CENTER);
    CHECK_EQ_INT(m_Elis.status.frame, 0);
    CHECK_EQ_INT(g_Rng, expected);
    Arena_Free(&arena);
}

TEST(circle_groups_keep_the_callers_cloud_policy)
{
    for (int32_t cloud = 0; cloud < 2; cloud++) {
        ARENA arena;
        Arena_Init(&arena, "elis", 4 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossElis.init();
        memset(m_Elis.background, 0, 128 * 96);
        M_BossSetup(&f.assets, &f.miko);
        m_Elis.status.phase = ELIS_PHASE_PATTERNS_1;
        m_Elis.pattern = 3;
        m_Elis.status.frame = 200;
        m_Elis.circle.frame = 40;
        m_Elis.circle.angle = 64;
        m_Elis.pattern_state = PELLET_GROUP_SINGLE_AIMED;
        m_Elis.hp_bar_filled = true;
        m_Pellets.spawn_with_cloud = cloud != 0;
        Wait_BeginApplication();
        const size_t used = arena.used;
        CHECK(M_BossUpdate(&f.assets, &f.miko, 0));
        int32_t count = 0;
        for (int32_t i = 0; i < PELLETS_COUNT; i++) {
            count += cloud //
                ? m_Pellets.slots[i].cloud_frame != 0
                : m_Pellets.slots[i].moving;
        }
        CHECK_EQ_INT(count, 23);
        CHECK_EQ_INT(m_Pellets.spawn_with_cloud, cloud != 0);
        CHECK(m_Pellets.interlace);
        CHECK_EQ_INT(arena.used, used);
        Arena_Free(&arena);
    }
}

TEST(full_missile_pool_still_consumes_pattern_randomness)
{
    ARENA arena;
    Arena_Init(&arena, "elis", 4 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossElis.init();
    memset(m_Elis.background, 0, 128 * 96);
    M_BossSetup(&f.assets, &f.miko);
    m_Elis.status.phase = ELIS_PHASE_PATTERNS_1;
    m_Elis.pattern = 2;
    m_Elis.status.frame = 59;
    m_Elis.hp_bar_filled = true;
    m_Elis.pattern_state = 15;
    for (int32_t i = 0; i < MISSILES_COUNT; i++) {
        m_Missiles.slots[i] = (MISSILE) {
            .left = 200 * 16,
            .top = 200 * 16,
            .previous_left = -1,
            .flag = MISSILE_MOVING,
        };
    }
    Wait_BeginApplication();
    CHECK(M_BossUpdate(&f.assets, &f.miko, 0));
    m_Elis.status.frame = 62;
    uint32_t expected = g_Rng;
    MasterRng_Next(&expected);
    MasterRng_Next(&expected);
    CHECK(M_BossUpdate(&f.assets, &f.miko, 1));
    CHECK_EQ_INT(g_Rng, expected);
    for (int32_t i = 0; i < MISSILES_COUNT; i++) {
        CHECK_EQ_INT(m_Missiles.slots[i].flag, MISSILE_MOVING);
        CHECK_EQ_INT(m_Missiles.slots[i].left, 200 * 16);
    }
    Arena_Free(&arena);
}
