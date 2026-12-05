#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_world.h"
#include "th01/bosses/fights/konngara.c"
#include "th01/gameplay.h"
#include "th01/hud_hp.c"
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
#include "th01/stage_objects.c"

#include "core/base/arena.h"

#include <string.h>

static void M_BossSetup(const KONNGARA_ASSETS *const assets)
{
    const BOSS_CONTEXT ctx = {};
    g_BossKonngara.setup(assets, &ctx);
}

static void M_BossBeginEntrance(const KONNGARA_ASSETS *const assets)
{
    g_BossKonngara.begin_entrance(assets);
}

static bool M_BossResumeEntrance(const KONNGARA_ASSETS *const assets)
{
    const BOSS_CONTEXT ctx = {};
    return g_BossKonngara.resume_entrance(assets, &ctx);
}

static bool M_BossUpdate(const KONNGARA_ASSETS *const assets)
{
    const BOSS_CONTEXT ctx = {};
    return g_BossKonngara.update(assets, &ctx);
}

static void M_Assets(KONNGARA_ASSETS *const a, ARENA *const arena)
{
    *a = (KONNGARA_ASSETS) {};
    a->head = (BOS) {
        80,
        80,
        3,
        Arena_AllocZ(arena, 80 * 80 * 3),
        Arena_AllocZ(arena, 80 * 80 * 3),
    };
    a->face = (BOS) {
        80,
        32,
        6,
        Arena_AllocZ(arena, 80 * 32 * 6),
        Arena_AllocZ(arena, 80 * 32 * 6),
    };
    a->aim = (BOS) {
        80,
        32,
        3,
        Arena_AllocZ(arena, 80 * 32 * 3),
        Arena_AllocZ(arena, 80 * 32 * 3),
    };
    a->body.count = 16;
    uint8_t *const pixels = Arena_AllocZ(arena, VIDEO_PAGE_SIZE);
    uint8_t *const coverage = Arena_AllocZ(arena, VIDEO_PAGE_SIZE);
    for (int32_t i = 0; i < 16; i++) {
        a->body.images[i] =
            (GRX) { .stream_count = 1, .pixels = pixels, .coverage = coverage };
    }
    PI_IMAGE *const images[] = {
        &a->scroll,    &a->upper,     &a->layers[0],
        &a->layers[1], &a->layers[2], &a->layers[3],
    };
    for (int32_t i = 0; i < 6; i++) {
        *images[i] = (PI_IMAGE) {
            .width = 640,
            .height = 400,
            .has_palette = true,
            .pixels = pixels,
        };
    }
    a->diamond = pixels;
    a->flake = pixels;
}

TEST(setup_resets_hp_and_face_but_preserves_history)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara", 1024 * 1024);
    KONNGARA_ASSETS assets;
    M_Assets(&assets, &arena);
    memset(&g_Palette, 0, sizeof(g_Palette));
    g_Palette.saved.colors[10][1] = 7;
    memset(&m_Health, 0, sizeof(m_Health));

    memset(&m_Konngara, 0xa5, sizeof(m_Konngara));
    g_BossKonngara.init();
    CHECK_EQ_INT(m_Konngara.ray_previous_x, 999);
    CHECK_EQ_INT(m_Konngara.ray_previous_y, 999);
    m_Konngara.hit = (BOSS_HIT) { 27, true };
    m_Konngara.pattern_state = 32;
    m_Konngara.diamond_edges_frame = 91;
    m_Konngara.two_snakes.left[1][3] = 172;
    m_Konngara.ray_previous_x = 44;
    m_Konngara.finished = true;
    const size_t used = arena.used;
    M_BossSetup(&assets);
    CHECK((*g_Boss) == &m_Konngara.status);
    CHECK_EQ_INT(arena.used, used);
    CHECK_EQ_INT(m_Konngara.status.hp, 18);
    CHECK_EQ_INT(m_Konngara.status.phase, KONNGARA_PHASE_START);
    CHECK_EQ_INT(m_Konngara.face_direction, 2);
    CHECK_EQ_INT(m_Konngara.face_expression, 0);
    CHECK(m_Konngara.direction_can_change);
    CHECK(!m_Konngara.finished);
    CHECK_EQ_INT(m_Health.first_white, 16);
    CHECK_EQ_INT(m_Health.first_redwhite, 10);
    CHECK_EQ_INT(m_Konngara.boss_palette.colors[10][1], 7);
    CHECK_EQ_INT(m_Konngara.hit.frame, 27);
    CHECK(m_Konngara.hit.invincible);
    CHECK_EQ_INT(m_Konngara.pattern_state, 32);
    CHECK_EQ_INT(m_Konngara.diamond_edges_frame, 91);
    CHECK_EQ_INT(m_Konngara.two_snakes.left[1][3], 172);
    CHECK_EQ_INT(m_Konngara.ray_previous_x, 44);
    Arena_Free(&arena);
}

TEST(validation_requires_all_sixteen_images_and_masks)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara validation", 1024 * 1024);
    KONNGARA_ASSETS a;
    M_Assets(&a, &arena);
    CHECK(Result_Ignore(M_ValidateAssets(&a)));
    a.body.count = 7;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    a.body.count = 16;
    a.body.images[15].coverage = nullptr;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    a.body.images[15].coverage = a.body.images[0].coverage;
    a.flake = nullptr;
    CHECK(!Result_Ignore(M_ValidateAssets(&a)));
    Arena_Free(&arena);
}

typedef struct {
    KONNGARA_ASSETS assets;
    GAME_TEXT_FONT font;
    PTN stage;
} FIXTURE;

static void M_Fixture(FIXTURE *const f, ARENA *const arena)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    M_Assets(&f->assets, arena);
    const ALLOCATOR *const a = Arena_Allocator(arena);
    Video_Init(a);
    Tram_Init(a);
    Hud_Init(a);
    HudHp_Init(a);
    GAME_TEXT_GLYPH glyphs[10] = {};
    for (uint32_t i = 0; i < 10; i++) {
        glyphs[i].codepoint = 0xff10 + i;
        glyphs[i].width = 16;
        for (int32_t y = 0; y < 16; y++) {
            glyphs[i].rows[y] = 0x8000u >> ((i + y) % 16);
        }
    }
    CHECK(Result_Ignore(GameText_LoadGlyphs(glyphs, 10, a, &f->font)));
    f->stage = (PTN) { .count = 4, .pixels = Allocator_Alloc(a, 4096) };
    memset(f->stage.pixels, PTN_TRANSPARENT, 4096);
    m_Player.left = 300;
    m_Player.invincible = true;
    TestSession_Edit()->lives = 3;
    m_Orb.top = 64;
    m_Orb.previous_top = 64;
    Hud_Load(nullptr, &f->stage, &f->font);
    TestSession_Edit()->frame_rand = 0x12345678;
    g_BossKonngara.init();
    M_BossSetup(&f->assets);
    TestSession_Edit()->settings.difficulty = DIFFICULTY_EASY;
}

TEST(entrance_retains_stage_palette_and_suspends_without_repeating_effects)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara entrance", 2 * 1024 * 1024);
    FIXTURE f;
    M_Fixture(&f, &arena);
    f.assets.scroll.palette[10] = (GFX_COLOR) { 0, 119, 0, 255 };
    f.assets.upper.palette[10] = (GFX_COLOR) { 221, 0, 0, 255 };
    f.assets.layers[3].palette[10] = (GFX_COLOR) { 34, 51, 68, 255 };
    m_StageObjects.portal_active = true;
    m_StageObjects.destination_left = 77;
    g_Rng = 91;
    Video_SelectDrawingPage(1);
    memset(&g_StagePalette, 0x07, sizeof(g_StagePalette));
    const PALETTE before = g_StagePalette;
    const size_t used = arena.used;
    M_BossBeginEntrance(&f.assets);
    CHECK_EQ_INT(m_Konngara.head.sprites.width_bytes, 10);
    CHECK_EQ_INT(m_Konngara.stage_palette.colors[10][1], 7);
    CHECK_EQ_INT(g_Rng, 91);
    CHECK(m_StageObjects.entrance_done && m_StageObjects.portal_active);
    CHECK_EQ_INT(m_StageObjects.destination_left, 77);
    Wait_BeginApplication();
    int32_t polls = 0;
    while (!M_BossResumeEntrance(&f.assets)) {
        CHECK(memcmp(&g_StagePalette, &before, sizeof(before)) == 0);
        const KONNGARA snapshot = m_Konngara;
        for (int32_t i = 0; i < 3; i++) {
            CHECK(!M_BossResumeEntrance(&f.assets));
            CHECK(memcmp(&m_Konngara, &snapshot, sizeof(m_Konngara)) == 0);
        }
        Wait_VSync();
        CHECK(++polls < 2000);
    }
    CHECK_EQ_INT(g_Palette.resource.colors[10][0], 2);
    CHECK_EQ_INT(g_Palette.saved.colors[10][0], 13);
    CHECK_EQ_INT(m_Konngara.stage_palette.colors[10][1], 7);
    CHECK_EQ_INT(arena.used, used);
    CHECK(memcmp(g_Video->pages[0], g_Video->pages[1], VIDEO_PAGE_SIZE) == 0);
    CHECK_EQ_INT(m_Konngara.status.hp, 18);
    CHECK(
        memcmp(&g_StagePalette, &m_Konngara.stage_palette, sizeof(PALETTE))
        == 0);
    Arena_Free(&arena);
}

TEST(all_patterns_complete_with_real_projectile_pools_on_every_rank)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara patterns", 2 * 1024 * 1024);
    for (int32_t rank = 0; rank < 4; rank++) {
        for (int16_t pattern = 0; pattern < 12; pattern++) {
            Arena_Reset(&arena);
            FIXTURE f;
            M_Fixture(&f, &arena);
            TestSession_Edit()->settings.difficulty = rank;
            TestSession_Edit()->settings.difficulty = rank;
            m_Konngara.status.phase = KONNGARA_PHASE_FINAL;
            m_Konngara.pattern = pattern;
            m_Konngara.status.frame = 0;
            m_Konngara.hit.frame = 0;
            m_Konngara.patterns_done = 1;
            const size_t used = arena.used;
            Wait_BeginApplication();
            int32_t frames = 0;
            do {
                CHECK(M_BossUpdate(&f.assets));
                for (int32_t i = 0; i < PELLETS_COUNT; i++) {
                    m_Pellets.slots[i].moving = false;
                }
                for (int32_t i = 0; i < 10; i++) {
                    m_Lasers.slots[i].alive = false;
                }
                Wait_VSync();
                CHECK(++frames < 1500);
            } while (m_Konngara.pattern != 99);
            CHECK_EQ_INT(m_Konngara.status.frame, 0);
            CHECK_EQ_INT(m_Konngara.status.hp, 18);
            CHECK_EQ_INT(arena.used, used);
            CHECK(!g_Stage->game_cleared);
        }
    }
    Arena_Free(&arena);
}

TEST(custom_final_defeat_finishes_bonus_and_stays_inert)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara defeat", 2 * 1024 * 1024);
    FIXTURE f;
    M_Fixture(&f, &arena);
    m_Konngara.status.phase = KONNGARA_PHASE_FINAL;
    m_Konngara.pattern = 99;
    m_Konngara.status.frame = 0;
    m_Konngara.status.hp = 0;
    Stage_BeginRun(UINT32_MAX - 100, g_Stage->flip_cycle);
    f.assets.scroll.palette[7] = (GFX_COLOR) { 255, 255, 255, 255 };
    g_Palette.saved.colors[7][0] = 15;
    Wait_BeginApplication();
    const size_t used = arena.used;
    int32_t polls = 0;
    while (!M_BossUpdate(&f.assets)) {
        const KONNGARA snapshot = m_Konngara;
        CHECK(!g_Stage->game_cleared);
        for (int32_t i = 0; i < 3; i++) {
            CHECK(!M_BossUpdate(&f.assets));
            CHECK(memcmp(&m_Konngara, &snapshot, sizeof(m_Konngara)) == 0);
        }
        Wait_VSync();
        CHECK(++polls < 1200);
    }
    CHECK(
        g_Stage->game_cleared && m_Konngara.finished && !m_Konngara.defeating);
    CHECK_EQ_INT(g_Stage->score, 49899);
    CHECK_EQ_INT(g_Video->scroll_top, 0);
    CHECK_EQ_INT(m_Konngara.status.frame, 65);
    CHECK_EQ_INT(m_Konngara.scroll_frame, 264);
    const KONNGARA snapshot = m_Konngara;
    for (int32_t i = 0; i < 100; i++) {
        Wait_VSync();
        CHECK(M_BossUpdate(nullptr));
        CHECK(memcmp(&m_Konngara, &snapshot, sizeof(m_Konngara)) == 0);
    }
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(entrance_pan_copies_visible_alias_after_hidden_rows)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara pan", 2 * 1024 * 1024);
    FIXTURE f;
    M_Fixture(&f, &arena);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    m_Konngara.entrance_active = true;
    m_Konngara.entrance_stage = KONNGARA_ENTRANCE_PAN_STEP;
    m_Konngara.scroll_line = 400;
    Wait_BeginApplication();
    CHECK(!M_BossResumeEntrance(&f.assets));
    CHECK_EQ_INT(g_Video->pages[0][0], 6);
    CHECK_EQ_INT(g_Video->pages[0][14335], 6);
    CHECK_EQ_INT(g_Video->pages[0][14336], 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(m_Konngara.scroll_line, 368);
    Arena_Free(&arena);
}

TEST(hit_tests_current_orb_at_inclusive_rectangle_edges)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara hit", 2 * 1024 * 1024);
    const int16_t points[][2] = {
        { 288, 120 }, { 352, 160 }, { 287, 120 },
        { 353, 160 }, { 288, 119 }, { 352, 161 },
    };
    for (int32_t i = 0; i < 6; i++) {
        Arena_Reset(&arena);
        FIXTURE f;
        M_Fixture(&f, &arena);
        m_Konngara.status.phase = KONNGARA_PHASE_FINAL;
        m_Konngara.pattern = 99;
        m_Orb.left = points[i][0];
        m_Orb.top = points[i][1];
        m_Orb.previous_left = 300;
        m_Orb.previous_top = 140;
        Wait_BeginApplication();
        CHECK(M_BossUpdate(&f.assets));
        CHECK_EQ_INT(m_Konngara.status.hp, i < 2 ? 17 : 18);
        CHECK_EQ_INT(g_Stage->score, i < 2 ? 10000 : 0);
    }
    Arena_Free(&arena);
}

TEST(last_orb_hit_draws_every_cached_kuji_then_adds_final_bonus)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara final hit", 8 * 1024 * 1024);
    FIXTURE f;
    M_Fixture(&f, &arena);
    for (int32_t i = 7; i <= 15; i++) {
        GRX *const image = &f.assets.body.images[i];
        image->pixels = Arena_AllocZ(&arena, VIDEO_PAGE_SIZE);
        image->coverage = Arena_AllocZ(&arena, VIDEO_PAGE_SIZE);
        image->coverage[0] = 1;
        image->pixels[0] = i - 7;
    }
    m_Konngara.status.phase = KONNGARA_PHASE_FINAL;
    m_Konngara.pattern = 99;
    m_Konngara.status.hp = 1;
    m_Orb.left = 320;
    m_Orb.top = 140;
    g_Video->pages[0][0] = 9;
    Wait_BeginApplication();
    const size_t used = arena.used;
    int32_t images = 0;
    int32_t last_image = -1;
    int32_t polls = 0;
    while (!M_BossUpdate(&f.assets)) {
        if (m_Konngara.defeat_stage == KONNGARA_DEFEAT_KUJI
            && m_Konngara.animation_frame != last_image) {
            CHECK_EQ_INT(g_Video->pages[0][0], images);
            last_image = m_Konngara.animation_frame;
            images++;
        }
        Wait_VSync();
        CHECK(++polls < 1200);
    }
    CHECK_EQ_INT(images, 9);
    CHECK_EQ_INT(m_Konngara.status.hp, 0);
    CHECK_EQ_INT(g_Stage->score, 60000);
    CHECK(g_Stage->game_cleared && m_Konngara.finished);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(siddham_layers_use_key_fifteen_and_retain_the_resource_palette)
{
    ARENA arena;
    Arena_Init(&arena, "Konngara overlays", 2 * 1024 * 1024);
    FIXTURE f;
    M_Fixture(&f, &arena);
    uint8_t pixels[] = { 15, 9 };
    for (int32_t i = 0; i < 4; i++) {
        f.assets.layers[i].pixels = pixels;
        f.assets.layers[i].width = 2;
        f.assets.layers[i].height = 1;
        f.assets.layers[i].transparent = 9;
        f.assets.layers[i].has_position = true;
        f.assets.layers[i].x = 80;
        f.assets.layers[i].y = 80;
    }
    f.assets.layers[3].palette[10] = (GFX_COLOR) { 51, 68, 85, 255 };
    g_Video->pages[0][0] = 6;
    m_Konngara.entrance_active = true;
    m_Konngara.entrance_stage = KONNGARA_ENTRANCE_FLASH;
    Wait_BeginApplication();
    CHECK(!M_BossResumeEntrance(&f.assets));
    CHECK_EQ_INT(g_Video->pages[0][0], 6);
    CHECK_EQ_INT(g_Video->pages[0][1], 9);
    CHECK_EQ_INT(g_Palette.resource.colors[10][0], 3);
    CHECK_EQ_INT(g_Palette.saved.colors[9][0], 14);
    CHECK_EQ_INT(g_Palette.saved.colors[9][1], 14);
    CHECK_EQ_INT(g_Palette.saved.colors[9][2], 14);
    Arena_Free(&arena);
}
