#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/select.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/audio.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/scenes/select.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    SELECT_ASSETS assets;
    SESSION *session;
} FIXTURE;

static HIGH_SCORES m_HighScores;
const HIGH_SCORES *const g_HighScores = &m_HighScores;

static int16_t m_Effects[32];
static size_t m_EffectCount;
static const SETTINGS m_Options = { .difficulty = 1, .lives = 4, .bombs = 2 };

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    CHECK(m_EffectCount < ARRAY_SIZE(m_Effects));
    m_Effects[m_EffectCount++] = id;
}

// Fills a one-image bank with a single color.
static void M_Bank(
    SPRITE_BANK *const bank, const uint16_t width, const uint16_t height,
    const CDG_LAYOUT layout, const uint8_t color)
{
    SPRITE_PIXEL *const pixels = Mem_AllocZ(width * height * sizeof(*pixels));
    for (size_t i = 0; i < (size_t)width * height; i++) {
        pixels[i] = (SPRITE_PIXEL) { .color = color, .mask = true };
    }
    *bank = (SPRITE_BANK) {
        .width = width,
        .height = height,
        .count = 1,
        .layout = layout,
        .pixels = pixels,
    };
}

static void M_Init(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    memset(&m_HighScores, 0, sizeof(m_HighScores));
    m_EffectCount = 0;
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    f->assets.background.width = VIDEO_WIDTH;
    f->assets.background.height = VIDEO_HEIGHT;
    uint8_t *const background = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(background, 6, VIDEO_VISIBLE_SIZE);
    f->assets.background.pixels = background;
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        M_Bank(
            &f->assets.portraits[character], 224, 160, CDG_COLORS,
            (uint8_t)(2 + character));
    }
    M_Bank(&f->assets.locked, 224, 160, CDG_COLORS, 9);
    M_Bank(&f->assets.cleared, 64, 16, CDG_ALPHA_COLORS, 15);
    Settings_Set(&m_Options);
    Session_Init();
    f->session = TestSession_Edit();
    Wait_BeginApplication();
    Wait_BeginProgram();
}

static void M_Begin(FIXTURE *const f, const bool extra)
{
    Session_PrepareSelection(extra);
    fake_Assets.selection = f->assets;
    fake_Scene = (FAKE_SCENE) {};
    const INPUT_SAMPLE clear = {};
    Input_Clear();
    Input_Store(&clear);
    CHECK(Result_Ignore(g_SceneSelect.begin(SCENE_TITLE)));
    CHECK_EQ_INT(fake_Scene.notifies, 0);
}

// Updates once, then once after each of edges VSyncs, on one sample, up
// to the first notify, which the driver would act on.
static void M_Step(const unsigned edges, const INPUT_SAMPLE sample)
{
    Input_Store(&sample);
    g_SceneSelect.update();
    for (unsigned i = 0; i < edges && fake_Scene.notifies == 0; i++) {
        Wait_VSync();
        g_SceneSelect.update();
    }
}

static void M_End(FIXTURE *const f)
{
    g_SceneSelect.end(SCENE_TITLE);
    Mem_Free(f->assets.background.pixels);
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        Mem_Free((void *)f->assets.portraits[character].pixels);
    }
    Mem_Free((void *)f->assets.locked.pixels);
    Mem_Free((void *)f->assets.cleared.pixels);
    Video_Shutdown();
}

static uint8_t M_Pixel(const unsigned page, const int x, const int y)
{
    return g_Video->pages[page][y * VIDEO_WIDTH + x];
}

TEST(normal_raises_reimu_and_darkens_the_others)
{
    FIXTURE f;
    M_Init(&f);
    m_HighScores.cleared[CHARACTER_MARISA][1] = true;
    M_Begin(&f, false);
    M_Step(40, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (unsigned page = 0; page < 2; page++) {
        CHECK_EQ_INT(M_Pixel(page, 8, 40), 2);
        CHECK_EQ_INT(M_Pixel(page, 239, 48), 1);
        CHECK_EQ_INT(M_Pixel(page, 16, 207), 1);
        CHECK_EQ_INT(M_Pixel(page, 15, 207), 6);
        CHECK_EQ_INT(M_Pixel(page, 272, 48), 1);
        CHECK_EQ_INT(M_Pixel(page, 273, 48), 3);
        CHECK_EQ_INT(M_Pixel(page, 272, 49), 3);
        CHECK_EQ_INT(M_Pixel(page, 271, 47), 6);
        CHECK_EQ_INT(M_Pixel(page, 432, 193), 15);
        CHECK_EQ_INT(M_Pixel(page, 433, 193), 1);
        CHECK_EQ_INT(M_Pixel(page, 400, 224), 1);
        CHECK_EQ_INT(M_Pixel(page, 401, 224), 5);
    }
    CHECK_EQ_INT(m_EffectCount, 0);
    M_End(&f);
}

TEST(moves_toggle_across_and_vertically_after_a_release)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(40, (INPUT_SAMPLE) { .right = true });
    CHECK_EQ_INT(m_EffectCount, 0);
    M_Step(1, (INPUT_SAMPLE) {});
    M_Step(4, (INPUT_SAMPLE) { .right = true });
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(m_Effects[0], AUDIO_EFFECT_SHOT);
    CHECK_EQ_INT(M_Pixel(0, 264, 40), 3);
    CHECK_EQ_INT(M_Pixel(0, 16, 48), 1);
    CHECK_EQ_INT(M_Pixel(0, 8, 40), 6);
    M_Step(4, (INPUT_SAMPLE) {});
    M_Step(4, (INPUT_SAMPLE) { .left = true, .down = true });
    CHECK_EQ_INT(m_EffectCount, 3);
    M_Step(4, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(M_Pixel(0, 152, 216), 4);
    CHECK_EQ_INT(M_Pixel(0, 264, 40), 6);
    M_Step(1, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(m_EffectCount, 4);
    CHECK_EQ_INT(m_Effects[3], AUDIO_EFFECT_ITEM);
    CHECK_EQ_INT(f.session->character, CHARACTER_MIMA);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    M_End(&f);
}

TEST(a_choice_fades_out_and_starts_the_run)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(40, (INPUT_SAMPLE) {});
    M_Step(4, (INPUT_SAMPLE) { .down = true });
    M_Step(4, (INPUT_SAMPLE) {});
    M_Step(40, (INPUT_SAMPLE) { .shot = true });
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_START);
    CHECK_EQ_INT(f.session->character, CHARACTER_MIMA);
    CHECK_EQ_INT(f.session->stage, STAGE_ONE);
    CHECK_EQ_INT(f.session->credit_lives, 4);
    CHECK_EQ_INT(f.session->end_sequence, END_SEQUENCE_IN_GAME);
    M_End(&f);
}

TEST(cancel_fades_out_and_closes_without_a_run)
{
    FIXTURE f;
    M_Init(&f);
    M_Begin(&f, false);
    M_Step(40, (INPUT_SAMPLE) {});
    M_Step(40, (INPUT_SAMPLE) { .cancel = true });
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK_EQ_INT(f.session->end_sequence, END_SEQUENCE_SCORE);
    CHECK_EQ_INT(m_EffectCount, 0);
    M_End(&f);
}

TEST(extra_starts_on_the_first_playable_and_rejects_locked_ones)
{
    FIXTURE f;
    M_Init(&f);
    m_HighScores.extra_playable[CHARACTER_MIMA] = true;
    m_HighScores.extra_playable[CHARACTER_YUUKA] = true;
    m_HighScores.cleared[CHARACTER_YUUKA][4] = true;
    M_Begin(&f, true);
    M_Step(40, (INPUT_SAMPLE) {});
    CHECK_EQ_INT(M_Pixel(0, 152, 216), 4);
    CHECK_EQ_INT(M_Pixel(0, 17, 48), 9);
    CHECK_EQ_INT(M_Pixel(0, 561, 368), 15);
    CHECK_EQ_INT(M_Pixel(0, 401, 224), 5);
    M_Step(4, (INPUT_SAMPLE) { .up = true });
    M_Step(4, (INPUT_SAMPLE) {});
    M_Step(4, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    M_Step(4, (INPUT_SAMPLE) {});
    M_Step(4, (INPUT_SAMPLE) { .up = true, .right = true });
    M_Step(4, (INPUT_SAMPLE) {});
    M_Step(40, (INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_START);
    CHECK_EQ_INT(f.session->character, CHARACTER_YUUKA);
    CHECK_EQ_INT(f.session->stage, STAGE_EXTRA);
    CHECK_EQ_INT(f.session->credit_lives, 3);
    M_End(&f);
}
