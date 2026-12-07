#include "tests/test.h"
#include "tests/th04/th04_session.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/scenes/main_menu.h"

#include "pc98/zun/palette.h"

typedef struct {
    MAIN_MENU_ASSETS assets;
    PI_IMAGE background;
    SESSION *session;
} FIXTURE;

static const TEXT_GLYPH m_Glyphs[] = {
    { .rows = { 0x8000 }, .selector = 0x3021, .advance = 16 },
    { .rows = { 0x8000 }, .selector = 'A', .advance = 8 },
};

static char m_Calls[1024];
static size_t m_CallCount;
static int16_t m_Effects[128];
static size_t m_EffectCount;
static SETTINGS m_Configured;
static bool m_FailConfigure;
static bool m_FailSong;

static void M_Call(const char call)
{
    CHECK(m_CallCount + 1 < sizeof(m_Calls));
    m_Calls[m_CallCount++] = call;
    m_Calls[m_CallCount] = '\0';
}

void Audio_ResetEffects(void)
{
    M_Call('r');
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    M_Call('e');
    CHECK(m_EffectCount < sizeof(m_Effects) / sizeof(*m_Effects));
    m_Effects[m_EffectCount++] = id;
}

void Audio_UpdateEffects(void)
{
    M_Call('u');
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}

void Audio_StopSong(void)
{
    M_Call('s');
}

RESULT Audio_Configure(const SETTINGS *const settings)
{
    M_Call('c');
    FAIL_IF(m_FailConfigure, "Synthetic menu configuration failure");
    m_Configured = *settings;
    return OK;
}

RESULT Audio_LoadSong(const MUSIC_ID song)
{
    M_Call('l');
    CHECK_EQ_INT(song, MUSIC_OP);
    FAIL_IF(m_FailSong, "Synthetic menu song failure");
    return OK;
}

void Audio_StartSong(void)
{
    M_Call('p');
}

static void M_ClearCalls(void)
{
    m_CallCount = 0;
    m_Calls[0] = '\0';
    m_EffectCount = 0;
}

static void M_Bank(
    SPRITE_BANK *const bank, const uint16_t width, const uint16_t count,
    const CDG_LAYOUT layout)
{
    bank->width = width;
    bank->height = 16;
    bank->count = count;
    bank->layout = layout;
    SPRITE_PIXEL *const pixels =
        Mem_AllocZ((size_t)width * 16 * count * sizeof(*pixels));
    for (size_t image = 0; image < count; image++) {
        pixels[image * width * 16].mask = true;
        pixels[image * width * 16].color = image + 2;
    }
    bank->pixels = pixels;
}

static void M_Begin(FIXTURE *const f, const bool extra)
{
    memset(f, 0, sizeof(*f));
    M_Bank(&f->assets.numerals, 96, 10, CDG_ALPHA);
    M_Bank(&f->assets.labels, 96, 25, CDG_ALPHA);
    M_Bank(&f->assets.cursors, 32, 2, CDG_ALPHA_COLORS);
    for (size_t i = 0; i < 26; i++) {
        f->assets.descriptions[i] = (FONTS_TEXT) { m_Glyphs, 2 };
    }
    f->background.width = 640;
    f->background.height = 400;
    f->background.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->background.pixels, 6, VIDEO_VISIBLE_SIZE);
    for (size_t color = 0; color < 16; color++) {
        f->background.palette[color] = (GFX_COLOR) {
            color * 17,
            (15 - color) * 17,
            255,
            255,
        };
    }
    const SETTINGS settings = {
        .rank = 1,
        .lives = 3,
        .bombs = 2,
        .bgm = 2,
        .sound_effects = 1,
        .turbo = true,
        .setup_complete = true,
    };
    Session_Init(&settings);
    f->session = TestSession_Edit();
    m_Configured = settings;
    m_FailSong = m_FailConfigure = false;
    M_ClearCalls();
    Video_Init(&g_HeapAllocator);
    Palette_Init(Video_SetDac);
    Menu_Init(&g_MainMenu);
    Palette_Import(f->background.palette);
    Palette_Show();
    Video_AccessPage(1);
    Draw_Picture(&f->background, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    MainMenu_Begin(&f->assets, &f->background, extra);
}

static void M_End(FIXTURE *const f)
{
    MainMenu_End();
    MainMenu_End();
    Video_Shutdown();
    Sprites_Free(&f->assets.numerals, &g_HeapAllocator);
    Sprites_Free(&f->assets.labels, &g_HeapAllocator);
    Sprites_Free(&f->assets.cursors, &g_HeapAllocator);
    Mem_Free(f->background.pixels);
}

static MAIN_MENU_EVENTS M_Update(const uint16_t keys)
{
    MAIN_MENU_EVENTS events;
    CHECK(Result_Ignore(MainMenu_Update(keys, &events)));
    return events;
}

static MAIN_MENU_EVENTS M_Press(const uint16_t keys)
{
    CHECK_EQ_INT(M_Update(0).action, MAIN_MENU_NONE);
    return M_Update(keys);
}

static void M_Options(void)
{
    M_Press(GAME_KEY_UP);
    M_Press(GAME_KEY_UP);
    CHECK(M_Press(GAME_KEY_OK).main_iteration);
    CHECK(!M_Update(0).main_iteration);
    M_ClearCalls();
}

static uint8_t M_Pixel(const size_t x, const size_t y)
{
    return g_Video->pages[0][y * 640 + x];
}

TEST(initial_palette_release_gate_locked_extra_and_both_vertical_moves)
{
    FIXTURE f;
    M_Begin(&f, false);
    Palette_SetColor(0, 123, 45, 67);
    const GFX_COLOR shown = g_Video->palette[0];
    CHECK_EQ_INT(M_Update(GAME_KEY_DOWN).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(m_CallCount, 0);
    CHECK_EQ_INT(g_Palette->colors[0][0], 123);
    CHECK(memcmp(&shown, &g_Video->palette[0], sizeof(shown)) == 0);
    CHECK_EQ_INT(M_Pixel(272, 224), 8);
    CHECK_EQ_INT(M_Pixel(272, 244), 12);
    CHECK_EQ_INT(M_Pixel(256, 224), 2);
    CHECK_EQ_INT(M_Pixel(352, 224), 3);
    CHECK_EQ_INT(M_Pixel(600, 384), 15);
    CHECK_EQ_INT(M_Pixel(616, 384), 15);
    CHECK_EQ_INT(M_Pixel(608, 384), 6);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_STR(m_Calls, "reu");
    CHECK_EQ_INT(m_Effects[0], 1);
    CHECK_EQ_INT(M_Pixel(272, 264), 8);
    M_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(m_EffectCount, 1);
    M_Press(GAME_KEY_UP | GAME_KEY_DOWN);
    CHECK_EQ_STR(m_Calls, "reureureu");
    CHECK_EQ_INT(m_EffectCount, 3);
    CHECK_EQ_INT(M_Pixel(272, 264), 8);
    M_End(&f);
}

TEST(foreign_game_extra_and_music_return_before_cancel_suffix)
{
    static const unsigned steps[] = { 0, 1, 3 };
    static const MAIN_MENU_ACTION actions[] = {
        MAIN_MENU_GAME,
        MAIN_MENU_EXTRA,
        MAIN_MENU_MUSIC,
    };
    for (size_t mode = 0; mode < 3; mode++) {
        FIXTURE f;
        M_Begin(&f, true);
        for (unsigned step = 0; step < steps[mode]; step++) {
            M_Press(GAME_KEY_DOWN);
        }
        const MAIN_MENU_EVENTS action = M_Press(GAME_KEY_OK | GAME_KEY_CANCEL);
        CHECK_EQ_INT(action.action, actions[mode]);
        CHECK(!action.quit);
        CHECK(action.main_iteration);
        CHECK_EQ_INT(m_Effects[m_EffectCount - 1], 11);
        Video_AccessPage(1);
        Video_Clear();
        Palette_SetTone(37);
        Palette_SetColor(0, 99, 88, 77);
        MainMenu_Return(GAME_KEY_CANCEL);
        const MAIN_MENU_EVENTS returned = M_Update(GAME_KEY_CANCEL);
        CHECK(!returned.quit);
        CHECK(returned.main_iteration);
        CHECK_EQ_INT(returned.action, MAIN_MENU_NONE);
        CHECK_EQ_INT(g_Palette->tone, 100);
        CHECK_EQ_INT(g_Palette->colors[0][0], 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK(
            memcmp(g_Video->pages[0], f.background.pixels, VIDEO_VISIBLE_SIZE)
            == 0);
        CHECK(
            memcmp(g_Video->pages[1], f.background.pixels, VIDEO_VISIBLE_SIZE)
            == 0);
        CHECK_EQ_INT(M_Update(GAME_KEY_OK).action, MAIN_MENU_NONE);
        CHECK_EQ_INT(
            M_Press(GAME_KEY_OK).action,
            mode == 1 ? MAIN_MENU_EXTRA : MAIN_MENU_GAME);
        MainMenu_Return(0);
        M_Update(0);
        M_End(&f);
    }
}

TEST(scores_return_uses_returned_cancel_and_leaves_restoration_to_scores)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Press(GAME_KEY_DOWN);
    const MAIN_MENU_EVENTS action = M_Press(GAME_KEY_OK | GAME_KEY_CANCEL);
    CHECK_EQ_INT(action.action, MAIN_MENU_SCORES);
    CHECK(!action.quit);
    Palette_SetTone(37);
    Video_AccessPage(1);
    MainMenu_Return(GAME_KEY_CANCEL);
    const MAIN_MENU_EVENTS returned = M_Update(0);
    CHECK(returned.quit);
    CHECK(returned.main_iteration);
    CHECK_EQ_INT(g_Palette->tone, 37);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    M_End(&f);
}

TEST(option_redraw_erases_the_first_row_of_the_following_label)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Options();
    CHECK_EQ_INT(M_Pixel(320, 272), 1);
    M_Press(GAME_KEY_DOWN);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Pixel(320, 272), 6);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Pixel(320, 272), 8);
    M_End(&f);
}

TEST(option_wraps_confirm_priority_deferred_effects_and_reset)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Options();
    for (int32_t rank = 0; rank < 4; rank++) {
        M_Press(GAME_KEY_RIGHT);
        CHECK_EQ_INT(f.session->options.rank, (rank + 2) % 4);
    }
    M_Press(GAME_KEY_OK | GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.rank, 2);
    M_Press(GAME_KEY_OK | GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.rank, 2);
    M_Press(GAME_KEY_DOWN);
    for (int32_t i = 0; i < 4; i++) {
        M_Press(GAME_KEY_RIGHT);
    }
    CHECK_EQ_INT(f.session->options.lives, 1);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.lives, 6);
    M_Press(GAME_KEY_DOWN);
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.bombs, 0);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.bombs, 2);
    M_Press(GAME_KEY_DOWN);
    M_ClearCalls();
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.bgm, 0);
    CHECK_EQ_INT(m_Configured.bgm, 0);
    CHECK_EQ_STR(m_Calls, "sclp");
    M_Press(GAME_KEY_DOWN);
    M_ClearCalls();
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.sound_effects, 2);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    CHECK_EQ_INT(m_Configured.sound_effects, 1);
    CHECK_EQ_INT(m_CallCount, 0);
    M_Press(GAME_KEY_DOWN);
    M_Press(GAME_KEY_RIGHT);
    CHECK(!f.session->options.turbo);
    M_Press(GAME_KEY_LEFT);
    CHECK(f.session->options.turbo);
    M_Press(GAME_KEY_DOWN);
    M_ClearCalls();
    const MAIN_MENU_EVENTS reset = M_Press(GAME_KEY_OK);
    CHECK(!reset.main_iteration);
    CHECK_EQ_STR(m_Calls, "sclp");
    CHECK_EQ_INT(f.session->options.rank, 1);
    CHECK_EQ_INT(f.session->options.lives, 3);
    CHECK_EQ_INT(f.session->options.bombs, 2);
    CHECK_EQ_INT(f.session->options.bgm, 2);
    CHECK_EQ_INT(f.session->options.sound_effects, 1);
    CHECK(f.session->options.turbo);
    CHECK(f.session->options.setup_complete);
    M_Update(GAME_KEY_OK);
    CHECK_EQ_STR(m_Calls, "sclp");
    M_End(&f);
}

TEST(option_quit_with_right_edits_effects_before_main_return)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Options();
    M_Press(GAME_KEY_UP);
    M_ClearCalls();
    const MAIN_MENU_EVENTS quit = M_Press(GAME_KEY_OK | GAME_KEY_RIGHT);
    CHECK(!quit.main_iteration);
    CHECK(!quit.quit);
    CHECK_EQ_STR(m_Calls, "reu");
    CHECK_EQ_INT(m_Effects[0], 11);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    CHECK_EQ_INT(m_Configured.sound_effects, 1);
    CHECK_EQ_INT(M_Pixel(320, 288), 8);
    CHECK(M_Update(GAME_KEY_DOWN).main_iteration);
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(M_Pixel(272, 304), 8);
    CHECK(!M_Press(GAME_KEY_OK).quit);
    CHECK(!M_Update(0).main_iteration);
    CHECK(!M_Press(GAME_KEY_CANCEL).main_iteration);
    CHECK(M_Update(0).main_iteration);
    M_End(&f);
}

TEST(audio_restart_failures_stop_after_the_failed_command)
{
    for (unsigned stage = 0; stage < 2; stage++) {
        FIXTURE f;
        M_Begin(&f, false);
        M_Options();
        for (unsigned row = 0; row < 3; row++) {
            M_Press(GAME_KEY_DOWN);
        }
        M_Update(0);
        M_ClearCalls();
        m_FailConfigure = stage == 0;
        m_FailSong = stage == 1;
        MAIN_MENU_EVENTS events;
        CHECK(!Result_Ignore(MainMenu_Update(GAME_KEY_RIGHT, &events)));
        CHECK_EQ_INT(f.session->options.bgm, 0);
        CHECK_EQ_STR(m_Calls, stage == 0 ? "sc" : "scl");
        M_End(&f);
    }
}
