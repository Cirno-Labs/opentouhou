#include "tests/test.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/font_assets.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/main_menu.h"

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

void Audio_LoadSong(const MUSIC_ID song)
{
    M_Call('l');
    CHECK_EQ_INT(song, MUSIC_OP);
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
        .difficulty = 1,
        .lives = 3,
        .bombs = 2,
        .music = 2,
        .sound_effects = 1,
        .turbo = true,
        .setup_complete = true,
    };
    Settings_Set(&settings);
    Session_Init();
    f->session = TestSession_Edit();
    m_Configured = settings;
    m_FailConfigure = false;
    M_ClearCalls();
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Menu_SetStrategy(&g_MainMenu);
    Palette_Import(f->background.palette);
    Palette_Show();
    Video_AccessPage(1);
    Draw_Picture(&f->background, 0, 0);
    Video_CopyPage(0);
    MainMenu_Begin(&f->assets, &f->background, extra);
}

static void M_End(FIXTURE *const f)
{
    MainMenu_End();
    MainMenu_End();
    Video_Shutdown();
    Mem_Free((void *)f->assets.numerals.pixels);
    Mem_Free((void *)f->assets.labels.pixels);
    Mem_Free((void *)f->assets.cursors.pixels);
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
    CHECK_EQ_INT(M_Pixel(272, 250), 14);
    CHECK_EQ_INT(M_Pixel(272, 270), 2);
    CHECK_EQ_INT(M_Pixel(256, 250), 2);
    CHECK_EQ_INT(M_Pixel(352, 250), 3);
    CHECK_EQ_INT(M_Pixel(600, 384), 9);
    CHECK_EQ_INT(M_Pixel(616, 384), 9);
    CHECK_EQ_INT(M_Pixel(608, 384), 6);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_STR(m_Calls, "reu");
    CHECK_EQ_INT(m_Effects[0], 1);
    CHECK_EQ_INT(M_Pixel(272, 290), 14);
    M_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(m_EffectCount, 1);
    M_Press(GAME_KEY_UP | GAME_KEY_DOWN);
    CHECK_EQ_STR(m_Calls, "reureureu");
    CHECK_EQ_INT(m_EffectCount, 3);
    CHECK_EQ_INT(M_Pixel(272, 290), 14);
    M_End(&f);
}

TEST(foreign_game_extra_and_music_return_to_their_rows)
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
        CHECK_EQ_INT(M_Press(GAME_KEY_OK).action, actions[mode]);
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
    CHECK_EQ_INT(M_Pixel(320, 298), 8);
    M_Press(GAME_KEY_DOWN);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Pixel(320, 298), 6);
    M_Press(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Pixel(320, 298), 14);
    M_End(&f);
}

TEST(option_wraps_confirm_priority_effects_at_once_and_reset)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Options();
    for (int32_t rank = 0; rank < 4; rank++) {
        M_Press(GAME_KEY_RIGHT);
        CHECK_EQ_INT(f.session->options.difficulty, (rank + 2) % 4);
    }
    M_Press(GAME_KEY_OK | GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.difficulty, 2);
    M_Press(GAME_KEY_OK | GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.difficulty, 2);
    M_Press(GAME_KEY_DOWN);
    for (int32_t i = 0; i < 4; i++) {
        M_Press(GAME_KEY_RIGHT);
    }
    CHECK_EQ_INT(f.session->options.lives, 1);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.lives, 6);
    M_Press(GAME_KEY_DOWN);
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.bombs, 3);
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.bombs, 0);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.bombs, 3);
    M_Press(GAME_KEY_DOWN);
    M_ClearCalls();
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.music, 0);
    CHECK_EQ_INT(m_Configured.music, 0);
    CHECK_EQ_STR(m_Calls, "sclp");
    M_Press(GAME_KEY_DOWN);
    M_ClearCalls();
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    M_Press(GAME_KEY_RIGHT);
    CHECK_EQ_INT(f.session->options.sound_effects, 2);
    M_Press(GAME_KEY_LEFT);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    CHECK_EQ_INT(m_Configured.sound_effects, 0);
    CHECK_EQ_STR(m_Calls, "ccc");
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
    CHECK_EQ_INT(f.session->options.difficulty, 1);
    CHECK_EQ_INT(f.session->options.lives, 3);
    CHECK_EQ_INT(f.session->options.bombs, 3);
    CHECK_EQ_INT(f.session->options.music, 2);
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
    CHECK_EQ_STR(m_Calls, "reuc");
    CHECK_EQ_INT(m_Effects[0], 11);
    CHECK_EQ_INT(f.session->options.sound_effects, 0);
    CHECK_EQ_INT(m_Configured.sound_effects, 0);
    CHECK_EQ_INT(M_Pixel(320, 314), 14);
    CHECK(M_Update(GAME_KEY_DOWN).main_iteration);
    CHECK_EQ_INT(m_EffectCount, 1);
    CHECK_EQ_INT(M_Pixel(272, 330), 14);
    CHECK(!M_Press(GAME_KEY_OK).quit);
    CHECK(!M_Update(0).main_iteration);
    CHECK(!M_Press(GAME_KEY_CANCEL).main_iteration);
    CHECK(M_Update(0).main_iteration);
    M_End(&f);
}

TEST(audio_restart_failure_stops_after_the_failed_command)
{
    FIXTURE f;
    M_Begin(&f, false);
    M_Options();
    for (unsigned row = 0; row < 3; row++) {
        M_Press(GAME_KEY_DOWN);
    }
    M_Update(0);
    M_ClearCalls();
    m_FailConfigure = true;
    MAIN_MENU_EVENTS events;
    CHECK(!Result_Ignore(MainMenu_Update(GAME_KEY_RIGHT, &events)));
    CHECK_EQ_INT(f.session->options.music, 0);
    CHECK_EQ_STR(m_Calls, "sc");
    M_End(&f);
}
