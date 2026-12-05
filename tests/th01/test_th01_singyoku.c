#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/bosses/entity.c"
#include "th01/bosses/fights/singyoku.c"
#include "th01/hud_hp.c"
#include "th01/orb.c"
#include "th01/orb.h"
#include "th01/particles.c"
#include "th01/pellets.c"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/player/player.c"
#include "th01/player/shots.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/sound.h"
#include "th01/stage_group.c"
#include "th01/wait.c"

#include "core/base/arena.h"
#include "core/io/reader.h"
#include "pc98/zun/master_rng.h"

#include <string.h>

static void M_BossSetup(const SINGYOKU_ASSETS *const assets)
{
    const BOSS_CONTEXT ctx = {};
    g_BossSingyoku.setup(assets, &ctx);
}

static int32_t m_RoutePushes;

static RESULT M_BeginNothing(const SCENE from)
{
    return OK;
}

// Counts route selection, which stays on top until the test pops it.
static RESULT M_BeginRouteSelect(const SCENE from)
{
    m_RoutePushes++;
    return OK;
}

static void M_UpdateNothing(void)
{
}

static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_BeginNothing,
    .update = M_UpdateNothing,
};

static const SCENE_STRATEGY m_RouteSelect = {
    .begin = M_BeginRouteSelect,
    .update = M_UpdateNothing,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = &m_Gameplay,
    [SCENE_ROUTE_SELECT] = &m_RouteSelect,
};

static const SCENE_EDGE m_GameplayEdges[] = {
    { .on = SCENE_EVENT_OPEN_ROUTE_SELECT, .push = SCENE_ROUTE_SELECT },
};

static const SCENE_EDGE m_RouteSelectEdges[] = {
    { .on = SCENE_EVENT_DONE, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = { m_GameplayEdges, ARRAY_SIZE(m_GameplayEdges) },
    [SCENE_ROUTE_SELECT] = {
        m_RouteSelectEdges,
        ARRAY_SIZE(m_RouteSelectEdges),
    },
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

static bool M_BossUpdate(const PTN *const miko, const INPUT_SAMPLE *const raw)
{
    const BOSS_CONTEXT ctx = { .miko = miko, .raw = raw };
    return g_BossSingyoku.update(nullptr, &ctx);
}

typedef struct {
    SINGYOKU_ASSETS assets;
    GAME_TEXT_FONT font;
    PTN stage;
    PTN miko;
    STAGE_GROUP cache[3];
} FIXTURE;

static void M_InitFixture(FIXTURE *const f, ARENA *const arena)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    GameInput_Init();
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    Video_Init(allocator);
    const uint8_t *const pixels = Arena_AllocZ(arena, 96 * 96 * 8);
    const uint8_t *const coverage = Arena_AllocZ(arena, 96 * 96 * 8);
    f->assets.sphere = (BOS) { 96, 96, 8, pixels, coverage };
    f->assets.flash = (BOS) { 96, 96, 3, pixels, coverage };
    f->assets.person = (BOS) { 96, 96, 5, pixels, coverage };
    f->assets.background = (PI_IMAGE) {
        .width = 640,
        .height = 400,
        .has_palette = true,
        .pixels = Arena_AllocZ(arena, VIDEO_PAGE_SIZE),
    };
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
    GAME_TEXT_GLYPH glyphs[96] = {};
    for (uint32_t i = 0; i < 90; i++) {
        glyphs[i].codepoint = 0xff01 + i;
    }
    const uint32_t others[] = {
        0x3000, 0x9b54, 0x754c, 0x3078, 0x5730, 0x7344,
    };
    for (int32_t i = 0; i < 6; i++) {
        glyphs[90 + i].codepoint = others[i];
    }
    for (int32_t i = 0; i < 96; i++) {
        glyphs[i].width = 16;
        for (int32_t y = 0; y < 16; y++) {
            glyphs[i].rows[y] = glyphs[i].codepoint == 0x3000
                ? 0
                : (uint16_t)(0x8000u >> ((i + y) % 16));
        }
    }
    CHECK(Result_Ignore(GameText_LoadGlyphs(glyphs, 96, a, &f->font)));
    f->stage = (PTN) { .count = 4, .pixels = Allocator_Alloc(a, 4096) };
    memset(f->stage.pixels, PTN_TRANSPARENT, 4096);
    f->stage.pixels[3 * 1024] = 7;
    f->miko = (PTN) { .count = 1, .pixels = Allocator_Alloc(a, 1024) };
    memset(f->miko.pixels, PTN_TRANSPARENT, 1024);
    f->miko.pixels[0] = 6;
    for (uint8_t id = 0; id < 3; id++) {
        uint8_t bytes[22 + 5 * 250] = {};
        bytes[22] = (uint8_t)(8 >> id);
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
        CHECK(Result_Ignore(
            StageGroup_LoadReader(&reader, id, a, &f->cache[id])));
        Reader_Close(&reader);
    }
    StageGroup_Activate(&f->cache[0]);
    TestSession_Edit()->route = 1;
    TestSession_Edit()->lives = 3;
    g_Rng = 0xb0500000;
    m_Player.invincible = true;
    m_Player.left = 300;
    m_Orb.previous_top = 64;
    Hud_Load(nullptr, &f->stage, &f->font);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_EASY;
}

static void M_Enter(FIXTURE *const f)
{
    const INPUT_SAMPLE raw = {};
    CHECK(!M_BossUpdate(&f->miko, &raw));
    for (int32_t frame = 0; frame < 200; frame++) {
        Wait_VSync();
        CHECK_EQ_INT(M_BossUpdate(&f->miko, &raw), frame == 199);
    }
    CHECK_EQ_INT(m_Singyoku.status.phase, SINGYOKU_PHASE_SPHERE);
    CHECK_EQ_INT(m_Singyoku.status.frame, 0);
}

TEST(setup_binds_real_banks_and_preserves_static_history)
{
    ARENA arena;
    Arena_Init(&arena, "singyoku", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    memset(g_Video->pages[0], 3, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 5, VIDEO_PAGE_SIZE);
    const size_t used = arena.used;
    g_BossSingyoku.init();
    m_Singyoku.status.frame = 77;
    m_Singyoku.pattern = 3;
    m_Singyoku.velocity_x = 999;
    m_Singyoku.velocity_y = -4;
    m_Singyoku.angle = 42;
    m_Singyoku.direction = -1;
    m_Singyoku.hp_bar_filled = true;
    m_Singyoku.hit = (BOSS_HIT) { .frame = 23, .invincible = true };
    m_Singyoku.sphere.previous_left = 17;
    m_Singyoku.sphere.lock_frame = 2;
    m_Singyoku.person.image = 5;
    m_Particles.cycle = 73;
    m_Particles.velocity_base[0] = 9;
    m_Particles.alive[0] = 255;
    M_BossSetup(&f.assets);
    CHECK((*g_Boss) == &m_Singyoku.status);
    CHECK_EQ_INT(arena.used, used);
    CHECK(m_Sprites.entities[0] == &f.assets.sphere);
    CHECK(m_Sprites.entities[1] == &f.assets.flash);
    CHECK(m_Sprites.entities[2] == &f.assets.person);
    CHECK_EQ_INT(m_Singyoku.sphere.left, 640);
    CHECK_EQ_INT(m_Singyoku.sphere.top, 64);
    CHECK_EQ_INT(m_Singyoku.sphere.orb_hitbox.left, 24);
    CHECK_EQ_INT(m_Singyoku.sphere.orb_hitbox.right, 72);
    CHECK_EQ_INT(m_Singyoku.sphere.move_clamp.right, 736);
    CHECK_EQ_INT(m_Singyoku.sphere.image, 0);
    CHECK_EQ_INT(m_Singyoku.sphere.previous_left, 17);
    CHECK_EQ_INT(m_Singyoku.sphere.lock_frame, 2);
    CHECK_EQ_INT(m_Singyoku.person.image, 5);
    CHECK_EQ_INT(m_Singyoku.status.phase, SINGYOKU_PHASE_START);
    CHECK_EQ_INT(m_Singyoku.status.hp, 8);
    CHECK_EQ_INT(m_Singyoku.status.frame, 77);
    CHECK_EQ_INT(m_Singyoku.hit.frame, 23);
    CHECK(m_Singyoku.hit.invincible && m_Singyoku.hp_bar_filled);
    CHECK_EQ_INT(m_Singyoku.pattern, 3);
    CHECK_EQ_INT(m_Singyoku.velocity_x, 999);
    CHECK_EQ_INT(m_Singyoku.direction, -1);
    CHECK_EQ_INT(m_Health.first_white, 6);
    CHECK_EQ_INT(m_Health.first_redwhite, 2);
    CHECK_EQ_INT(m_Particles.alive[0], 0);
    CHECK_EQ_INT(m_Particles.cycle, 73);
    CHECK_EQ_INT(m_Particles.velocity_base[0], 9);
    CHECK(
        memcmp(&m_Singyoku.boss_palette, &f.assets.palette, sizeof(PALETTE))
        == 0);
    CHECK(
        memcmp(&g_StagePalette, &m_Singyoku.post_defeat, sizeof(PALETTE)) == 0);
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(g_Video->pages[1][0], 5);
    CHECK_EQ_INT(g_Video->palette[5].red, 5 * 17);
    Arena_Free(&arena);
}

TEST(asset_validation_rejects_incomplete_and_wrong_sized_banks)
{
    ARENA arena;
    Arena_Init(&arena, "singyoku", 2 * 1024 * 1024);
    FIXTURE f;
    M_InitFixture(&f, &arena);
    CHECK(Result_Ignore(M_ValidateAssets(&f.assets)));
    f.assets.person.count = 4;
    CHECK(!Result_Ignore(M_ValidateAssets(&f.assets)));
    f.assets.person.count = 5;
    f.assets.flash.width = 80;
    CHECK(!Result_Ignore(M_ValidateAssets(&f.assets)));
    f.assets.flash.width = 96;
    f.assets.background.has_palette = false;
    CHECK(!Result_Ignore(M_ValidateAssets(&f.assets)));
    Arena_Free(&arena);
}

TEST(entrance_waits_all_frames_and_leaves_world_untouched)
{
    for (int32_t reuse = 0; reuse < 2; reuse++) {
        ARENA arena;
        Arena_Init(&arena, "singyoku", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        g_BossSingyoku.init();
        M_BossSetup(&f.assets);
        const size_t used = arena.used;
        Wait_BeginApplication();
        m_VSync.count1 = (uint16_t)reuse;
        m_VSync.count2 = g_WaitVSync->count2;
        const INPUT_SAMPLE raw = {};
        const PLAYER player = m_Player;
        const ORB orb = m_Orb;
        const uint32_t rng = g_Rng;
        CHECK(!M_BossUpdate(&f.miko, &raw));
        CHECK_EQ_INT(m_Singyoku.status.frame, 1 + reuse);
        CHECK_EQ_INT(m_Singyoku.hit.frame, 0);
        CHECK_EQ_INT(g_Palette.saved.colors[5][0], 0);
        const SINGYOKU frozen = m_Singyoku;
        CHECK(!M_BossUpdate(&f.miko, &raw));
        CHECK(memcmp(&m_Singyoku, &frozen, sizeof(m_Singyoku)) == 0);
        for (int32_t edge = 0; edge < 200 - reuse; edge++) {
            Wait_VSync();
            CHECK_EQ_INT(M_BossUpdate(&f.miko, &raw), edge == 199 - reuse);
        }
        CHECK_EQ_INT(m_Singyoku.status.phase, SINGYOKU_PHASE_SPHERE);
        CHECK_EQ_INT(m_Singyoku.pattern, 0);
        CHECK_EQ_INT(m_Singyoku.status.frame, 0);
        CHECK_EQ_INT(m_Singyoku.hit.frame, 0);
        CHECK(!m_Singyoku.hp_bar_filled);
        CHECK(memcmp(&m_Player, &player, sizeof(player)) == 0);
        CHECK(memcmp(&m_Orb, &orb, sizeof(orb)) == 0);
        CHECK_EQ_INT(g_Rng, rng);
        CHECK(
            memcmp(&g_Palette.saved, &m_Singyoku.boss_palette, sizeof(PALETTE))
            == 0);
        CHECK_EQ_INT(arena.used, used);
        Arena_Free(&arena);
    }
}

TEST(real_hit_controller_pushes_route_selection)
{
    for (int32_t rank = 0; rank < 4; rank++) {
        ARENA arena;
        Arena_Init(&arena, "singyoku", 2 * 1024 * 1024);
        FIXTURE f;
        M_Battle(&f, &arena);
        TestSession_Edit()->settings.difficulty = rank;
        TestSession_Edit()->settings.difficulty = rank;
        g_BossSingyoku.init();
        M_BossSetup(&f.assets);
        Wait_BeginApplication();
        M_Enter(&f);
        const size_t used = arena.used;
        const INPUT_SAMPLE raw = {};
        bool phase_two = false;
        for (int32_t step = 1;
             step <= 2400 && m_Singyoku.status.phase != SINGYOKU_PHASE_DEFEATED;
             step++) {
            const bool hit =
                step == 20 || step == 70 || (step >= 1620 && step % 50 == 20);
            m_Orb.previous_left =
                hit ? (int16_t)(m_Singyoku.sphere.left + 32) : 0;
            m_Orb.previous_top =
                hit ? (int16_t)(m_Singyoku.sphere.top + 32) : 64;
            TestSession_Edit()->frame_rand = (uint32_t)step;
            CHECK(M_BossUpdate(&f.miko, &raw));
            phase_two |= m_Singyoku.status.phase == SINGYOKU_PHASE_TRANSFORMS;
        }
        CHECK(phase_two);
        CHECK_EQ_INT(m_Singyoku.status.phase, SINGYOKU_PHASE_DEFEATED);
        CHECK_EQ_INT(m_Singyoku.status.hp, 0);
        CHECK_EQ_INT(g_Stage->score, 24000);
        CHECK_EQ_INT(m_Singyoku.pending, SINGYOKU_IDLE);
        m_Pellets.slots[0] = (PELLET) {
            .moving = true,
            .left = 100 * 16,
            .top = 100 * 16,
            .previous_left = 100 * 16,
            .previous_top = 100 * 16,
        };
        m_Pellets.slots[1] = (PELLET) { .cloud_frame = 7 };
        CHECK(!M_BossUpdate(&f.miko, &raw));
        CHECK(!m_Pellets.slots[0].moving);
        CHECK(!m_Pellets.slots[1].moving);
        CHECK_EQ_INT(m_Pellets.slots[1].cloud_frame, 7);
        CHECK_EQ_INT(m_Group.active->id, 0);
        CHECK(!g_Stage->cleared && !m_Player.is_hit);
        const SINGYOKU frozen = m_Singyoku;
        CHECK(!M_BossUpdate(&f.miko, &raw));
        CHECK(memcmp(&m_Singyoku, &frozen, sizeof(m_Singyoku)) == 0);
        const uint32_t rng = g_Rng;
        const uint32_t frame_rand = g_Session->frame_rand;
        CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
        Scene_Init(&m_Flow, &g_HeapAllocator);
        CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
        m_RoutePushes = 0;
        for (int32_t edge = 0; edge < 1000 && m_RoutePushes == 0; edge++) {
            Wait_VSync();
            CHECK(!M_BossUpdate(&f.miko, &raw));
        }
        CHECK_EQ_INT(m_RoutePushes, 1);
        CHECK_EQ_INT(m_Singyoku.pending, SINGYOKU_ROUTE);
        CHECK_EQ_INT(SceneTest_Top(), SCENE_ROUTE_SELECT);
        Scene_Notify(SCENE_EVENT_DONE);
        CHECK(M_BossUpdate(&f.miko, &raw));
        CHECK_EQ_INT(m_Singyoku.pending, SINGYOKU_FINISHED);
        CHECK_EQ_INT(m_RoutePushes, 1);
        CHECK_EQ_INT(g_Rng, rng);
        CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
        CHECK_EQ_INT(arena.used, used);
        const SINGYOKU finished = m_Singyoku;
        CHECK(M_BossUpdate(&f.miko, &raw));
        CHECK(memcmp(&m_Singyoku, &finished, sizeof(m_Singyoku)) == 0);
        Arena_Free(&arena);
    }
}

TEST(full_pool_consumes_male_rng_and_crossing_fires_late)
{
    ARENA arena;
    Arena_Init(&arena, "singyoku", 2 * 1024 * 1024);
    FIXTURE f;
    M_Battle(&f, &arena);
    g_BossSingyoku.init();
    M_BossSetup(&f.assets);
    m_Singyoku.status.phase = SINGYOKU_PHASE_TRANSFORMS;
    m_Singyoku.sphere.left = 272;
    m_Singyoku.sphere.top = 96;
    m_Singyoku.pattern = 1;
    m_Singyoku.status.frame = 134;
    for (int32_t i = 0; i < PELLETS_COUNT; i++) {
        m_Pellets.slots[i].moving = true;
    }
    const PELLETS full = m_Pellets;
    uint32_t expected = g_Rng;
    for (int32_t i = 0; i < 10; i++) {
        MasterRng_Next(&expected);
    }
    const INPUT_SAMPLE raw = {};
    Wait_BeginApplication();
    CHECK(M_BossUpdate(&f.miko, &raw));
    CHECK_EQ_INT(g_Rng, expected);
    CHECK(memcmp(&m_Pellets, &full, sizeof(full)) == 0);
    m_Singyoku.status.frame = 159;
    CHECK(M_BossUpdate(&f.miko, &raw));
    CHECK_EQ_INT(m_Singyoku.person.image, 5);
    m_Singyoku.status.frame = 163;
    CHECK(M_BossUpdate(&f.miko, &raw));
    CHECK_EQ_INT(m_Singyoku.person.image, 5);
    m_Singyoku.pattern = 3;
    m_Singyoku.status.frame = 184;
    expected = g_Rng;
    for (int32_t i = 0; i < 20; i++) {
        MasterRng_Next(&expected);
    }
    CHECK(M_BossUpdate(&f.miko, &raw));
    CHECK_EQ_INT(g_Rng, expected);
    memset(&m_Pellets, 0, sizeof(m_Pellets));
    m_Singyoku.pattern = 2;
    for (int32_t i = 0; i < 3; i++) {
        m_Singyoku.status.frame = (int16_t)(239 + i * 8);
        CHECK(M_BossUpdate(&f.miko, &raw));
        CHECK(m_Pellets.slots[i * 2].moving);
        CHECK(m_Pellets.slots[i * 2 + 1].moving);
    }
    Arena_Free(&arena);
}
