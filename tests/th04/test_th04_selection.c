#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"
#include "th04/saves.h"
#include "th04/scene_run.h"
#include "th04/scenes/selection.h"

typedef struct {
    SELECTION_ASSETS assets;
    SPRITE_BANK portraits;
    SESSION session;
    WAIT_CLOCK clock;
    INPUT_FRAME input;
    uint8_t cleared[2][5];
} FIXTURE;

static HIGH_SCORES m_HighScores;
const HIGH_SCORES *const g_HighScores = &m_HighScores;

static int16_t m_Effects[128];
static size_t m_EffectCount;
static unsigned m_ForceStep;
static const SETTINGS m_Options = { .rank = 1, .lives = 6, .bombs = 0 };
static const TEXT_GLYPH m_Glyph = {
    .rows = { 0x4000 },
    .selector = 0x3021,
    .advance = 16,
};

void Audio_ResetEffects(void)
{
    CHECK_EQ_INT(m_ForceStep, 0);
    m_ForceStep = 1;
}

void Audio_PlayEffect(const int16_t effect)
{
    CHECK_EQ_INT(m_ForceStep, 1);
    CHECK(m_EffectCount < ARRAY_SIZE(m_Effects));
    m_Effects[m_EffectCount++] = effect;
    m_ForceStep = 2;
}

void Audio_UpdateEffects(void)
{
    CHECK_EQ_INT(m_ForceStep, 2);
    m_ForceStep = 0;
}

static void M_Init(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    m_EffectCount = m_ForceStep = 0;
    Video_Init(&g_HeapAllocator);
    Palette_Init();
    f->assets.background.width = VIDEO_WIDTH;
    f->assets.background.height = VIDEO_HEIGHT;
    uint8_t *const background = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(background, 6, VIDEO_VISIBLE_SIZE);
    f->assets.background.pixels = background;
    f->portraits.width = 256;
    f->portraits.height = 244;
    f->portraits.count = 2;
    f->portraits.layout = CDG_COLORS;
    SPRITE_PIXEL *const pixels = Mem_AllocZ(2 * 256 * 244 * sizeof(*pixels));
    for (size_t i = 0; i < 2 * 256 * 244; i++) {
        pixels[i].color = i < 256 * 244 ? 2 : 4;
    }
    f->portraits.pixels = pixels;
    for (size_t character = 0; character < 2; character++) {
        for (size_t line = 0; line < 2; line++) {
            f->assets.character_titles[character][line].glyphs = &m_Glyph;
            f->assets.character_titles[character][line].count = 1;
            f->assets.shot_titles[character][line].glyphs = &m_Glyph;
            f->assets.shot_titles[character][line].count = 1;
        }
    }
    f->assets.choose.glyphs = f->assets.cleared.glyphs = &m_Glyph;
    f->assets.choose.count = f->assets.cleared.count = 1;
    Session_Init(&f->session, &m_Options);
    Wait_Init(&f->clock);
    Wait_Begin(&f->clock, 0);
}

static void M_Begin(FIXTURE *const f, const bool extra)
{
    Session_PrepareSelection(&f->session, extra);
    Selection_Begin(
        &f->assets, &f->portraits, &f->session, &f->clock, &f->input,
        f->cleared);
}

static SELECTION_EVENTS M_Step(
    FIXTURE *const f, const unsigned edges, const INPUT_SAMPLE sample)
{
    SELECTION_EVENTS events = Selection_Update(&sample);
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&f->clock);
        events = Selection_Update(&sample);
    }
    return events;
}

static void M_Release(FIXTURE *const f)
{
    Mem_Free(f->assets.background.pixels);
    Sprites_Free(&f->portraits, &g_HeapAllocator);
    Video_Shutdown();
}

static void M_End(FIXTURE *const f)
{
    Selection_End();
    M_Release(f);
}

static uint8_t M_Pixel(const unsigned page, const int x, const int y)
{
    return g_Video->pages[page][y * VIDEO_WIDTH + x];
}

TEST(first_gate_requires_release_and_direction_retains_the_mask_through_sync)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(&f, 20, (INPUT_SAMPLE) { .shot = true });
    CHECK_EQ_INT(m_EffectCount, 0);
    CHECK_EQ_INT(M_Pixel(0, 40, 44), 2);
    CHECK_EQ_INT(M_Pixel(0, 336, 52), 1);
    CHECK_EQ_INT(M_Pixel(0, 337, 52), 4);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .left = true, .right = true, .ok = true });
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(m_Effects[0], 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(M_Pixel(1, 40, 44), 6);
    CHECK_EQ_INT(M_Pixel(1, 328, 44), 4);
    CHECK_EQ_INT(M_Pixel(1, 591, 52), 1);
    CHECK_EQ_INT(M_Pixel(1, 592, 52), 6);
    M_Step(&f, 1, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(m_EffectCount, 1);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(m_EffectCount, 2);
    CHECK_EQ_INT(m_Effects[1], 11);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(f.session.character, CHARACTER_REIMU);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    const SELECTION_EVENTS chosen =
        M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
    CHECK(!chosen.complete);
    CHECK_EQ_INT(f.session.character, CHARACTER_MARISA);
    CHECK_EQ_INT(f.session.shot, SHOT_A);
    CHECK_EQ_INT(f.session.program, PROGRAM_OPENING);
    const SELECTION_EVENTS done = M_Step(&f, 18, (INPUT_SAMPLE) {});
    CHECK(done.complete);
    CHECK(!done.cancelled);
    CHECK_EQ_INT(done.character, CHARACTER_MARISA);
    CHECK_EQ_INT(g_Palette->tone, 0);
    M_End(&f);
}

TEST(normal_selects_all_four_loadouts)
{
    for (unsigned character = 0; character < 2; character++) {
        for (unsigned shot = 0; shot < 2; shot++) {
            FIXTURE f;
            M_Init(&f);
            M_Begin(&f, false);
            M_Step(&f, 20, (INPUT_SAMPLE) {});
            if (character != 0) {
                M_Step(&f, 1, (INPUT_SAMPLE) { .right = true });
                M_Step(&f, 3, (INPUT_SAMPLE) {});
                M_Step(&f, 1, (INPUT_SAMPLE) {});
            }
            M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
            M_Step(&f, 20, (INPUT_SAMPLE) {});
            if (shot != 0) {
                const size_t effects = m_EffectCount;
                M_Step(&f, 1, (INPUT_SAMPLE) { .up = true, .down = true });
                CHECK_EQ_INT(m_EffectCount, effects);
                M_Step(&f, 2, (INPUT_SAMPLE) {});
                CHECK_EQ_INT(m_EffectCount, effects + 1);
                CHECK_EQ_INT(m_Effects[effects], 1);
                M_Step(&f, 2, (INPUT_SAMPLE) {});
            }
            M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
            CHECK_EQ_INT(f.session.character, character);
            CHECK_EQ_INT(f.session.shot, shot);
            const SELECTION_EVENTS done = M_Step(&f, 18, (INPUT_SAMPLE) {});
            CHECK(done.complete && !done.cancelled);
            CHECK_EQ_INT(f.session.credit_lives, 6);
            CHECK_EQ_INT(f.session.credit_bombs, 0);
            M_End(&f);
        }
    }
}

TEST(extra_rejects_locked_candidates_but_keeps_sync_and_confirmation)
{
    FIXTURE f;
    M_Init(&f);
    f.cleared[CHARACTER_MARISA][3] = 2;
    f.cleared[CHARACTER_REIMU][0] = 3;
    f.cleared[CHARACTER_REIMU][4] = 3;
    M_Begin(&f, true);
    memset(f.cleared, 0, sizeof(f.cleared));
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .left = true, .ok = true });
    M_Step(&f, 2, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_EffectCount, 2);
    CHECK_EQ_INT(m_Effects[0], 1);
    CHECK_EQ_INT(m_Effects[1], 11);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .up = true, .ok = true });
    M_Step(&f, 2, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(f.session.character, CHARACTER_MARISA);
    CHECK_EQ_INT(f.session.shot, SHOT_B);
    CHECK_EQ_INT(f.session.credit_lives, 3);
    CHECK_EQ_INT(f.session.credit_bombs, 2);
    CHECK_EQ_INT(m_Effects[m_EffectCount - 2], 1);
    CHECK_EQ_INT(m_Effects[m_EffectCount - 1], 11);
    M_End(&f);
}

TEST(extra_without_any_selection_bits_keeps_the_original_fallback)
{
    FIXTURE f;
    M_Init(&f);
    f.cleared[CHARACTER_REIMU][4] = 3;
    M_Begin(&f, true);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
    const SELECTION_EVENTS done = M_Step(&f, 36, (INPUT_SAMPLE) { .ok = true });
    CHECK(done.complete && !done.cancelled);
    CHECK_EQ_INT(f.session.character, CHARACTER_MARISA);
    CHECK_EQ_INT(f.session.shot, SHOT_B);
    M_End(&f);
}

TEST(high_cancel_survives_shot_return_without_closing_the_gate)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .shot = true });
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(g_Palette->tone, 0);
    const SELECTION_EVENTS done =
        M_Step(&f, 36, (INPUT_SAMPLE) { .cancel = true });
    CHECK(done.complete && done.cancelled);
    CHECK_EQ_INT(f.session.program, PROGRAM_OPENING);
    M_End(&f);
}

TEST(low_direction_gate_requires_a_whole_mask_release)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 20, (INPUT_SAMPLE) { .right = true });
    CHECK_EQ_INT(m_EffectCount, 1);
    M_Step(&f, 2, (INPUT_SAMPLE) { .up_left = true });
    M_Step(&f, 2, (INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(m_EffectCount, 1);
    M_Step(&f, 1, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(m_EffectCount, 2);
    M_End(&f);
}

TEST(clear_mark_keeps_normal_weight_and_shot_titles_keep_bold_weight)
{
    FIXTURE f;
    M_Init(&f);
    f.cleared[CHARACTER_REIMU][1] = 1;
    M_Begin(&f, false);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(M_Pixel(0, 312, 316), 2);
    CHECK_EQ_INT(M_Pixel(0, 313, 316), 15);
    CHECK_EQ_INT(M_Pixel(0, 328, 316), 15);
    CHECK_EQ_INT(M_Pixel(0, 329, 316), 15);
    CHECK_EQ_INT(M_Pixel(0, 328, 340), 3);
    CHECK_EQ_INT(M_Pixel(0, 329, 340), 3);
    M_Step(&f, 20, (INPUT_SAMPLE) {});
    M_Step(&f, 1, (INPUT_SAMPLE) { .down = true });
    M_Step(&f, 2, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(M_Pixel(0, 313, 316), 15);
    CHECK_EQ_INT(M_Pixel(0, 328, 316), 3);
    CHECK_EQ_INT(M_Pixel(0, 328, 340), 15);
    M_End(&f);
}

static void M_SceneStep(const unsigned edges, const INPUT_SAMPLE sample)
{
    g_SceneRun.sample = &sample;
    g_SceneSelection.update();
    for (unsigned i = 0; i < edges; i++) {
        Wait_VSync(&g_SceneRun.clock);
        g_SceneSelection.update();
    }
    g_SceneRun.sample = nullptr;
}

TEST(scene_closes_when_cancelled_and_starts_main_on_a_choice)
{
    for (unsigned cancel = 0; cancel < 2; cancel++) {
        FIXTURE f;
        M_Init(&f);
        memset(&g_SceneRun, 0, sizeof(g_SceneRun));
        g_SceneRun.clock = f.clock;
        g_SceneRun.session = f.session;
        Session_PrepareSelection(&g_SceneRun.session, false);
        fake_Assets.selection = f.assets;
        fake_Assets.opening.menu.picture = f.portraits;
        fake_Scene = (FAKE_SCENE) {};
        const INPUT_SAMPLE clear = {};
        g_SceneRun.sample = &clear;
        CHECK(Result_Ignore(g_SceneSelection.begin(SCENE_OPENING)));
        M_SceneStep(20, (INPUT_SAMPLE) {});
        if (cancel != 0) {
            M_SceneStep(1, (INPUT_SAMPLE) { .shot = true });
            M_SceneStep(20, (INPUT_SAMPLE) {});
            M_SceneStep(1, (INPUT_SAMPLE) { .cancel = true });
            M_SceneStep(36, (INPUT_SAMPLE) { .cancel = true });
        } else {
            M_SceneStep(1, (INPUT_SAMPLE) { .ok = true });
            M_SceneStep(20, (INPUT_SAMPLE) {});
            M_SceneStep(1, (INPUT_SAMPLE) { .ok = true });
            CHECK(g_SceneRun.input.actions & GAME_KEY_OK);
            M_SceneStep(18, (INPUT_SAMPLE) {});
        }
        CHECK_EQ_INT(fake_Scene.notifies, 1);
        CHECK_EQ_INT(
            fake_Scene.event,
            cancel != 0 ? SCENE_EVENT_DONE : SCENE_EVENT_START);
        g_SceneRun.result = FAIL("Synthetic failure");
        M_SceneStep(1, (INPUT_SAMPLE) {});
        CHECK_EQ_INT(fake_Scene.notifies, 1);
        Result_Ignore(g_SceneRun.result);
        g_SceneRun.result = OK;
        g_SceneSelection.end(SCENE_OPENING);
        M_Release(&f);
    }
}
