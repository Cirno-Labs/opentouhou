#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_init.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_saves.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/assets/saves.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/logo.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/options.h"
#include "th02/scenes/scores.h"
#include "th02/scenes/select.h"
#include "th02/scenes/title.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/utils.h"

#include <string.h>

// Marks an update that requested no scene.
#define M_STAY ((SCENE) - 2)

typedef struct {
    ARENA arena;
    uint8_t pixels[3][32];
} FIXTURE;

static int m_Saves;
static const SCENE_STRATEGY *m_Scene;
// Holds the scene pushed over m_Scene, or nullptr.
static const SCENE_STRATEGY *m_Top;

static const SCENE_STRATEGY *M_Strategy(const SCENE scene)
{
    switch (scene) {
    case SCENE_LOGO:
        return &g_SceneLogo;
    case SCENE_SCORE_BROWSE:
        return &g_SceneScoreBrowse;
    case SCENE_MUSIC_ROOM:
        return &g_SceneMusicRoom;
    case SCENE_OPTIONS:
        return &g_SceneOptions;
    case SCENE_SELECT:
        return &g_SceneSelect;
    default:
        return &g_SceneTitle;
    }
}

// Begins scene, as the driver would switch to it from from.
static void M_Switch(const SCENE scene, const SCENE from)
{
    m_Top = nullptr;
    m_Scene = M_Strategy(scene);
    CHECK(IS_OK(m_Scene->begin(from)));
}

// Joins the fake's Audio_ calls, MusicOn queries left out.
static const char *M_Audio(void)
{
    static char out[256];
    out[0] = '\0';
    for (int i = 0; Fake_CallAt(i) != nullptr; i++) {
        const char *const name = Fake_CallAt(i);
        if (strncmp(name, "Audio_", 6) == 0
            && strcmp(name, "Audio_IsMusicOn") != 0) {
            if (out[0] != '\0') {
                strcat(out, ",");
            }
            strcat(out, name + 6);
        }
    }
    return out;
}

static void M_Sense(const uint16_t keys, const bool skip_logo)
{
    static INPUT_SAMPLE sample;
    memset(&sample, 0, sizeof(sample));
    sample.up = (keys & GAME_KEY_UP) != 0;
    sample.down = (keys & GAME_KEY_DOWN) != 0;
    sample.left = (keys & GAME_KEY_LEFT) != 0;
    sample.right = (keys & GAME_KEY_RIGHT) != 0;
    sample.shot = (keys & GAME_KEY_SHOT) != 0;
    sample.cancel = (keys & GAME_KEY_CANCEL) != 0;
    sample.ok = (keys & GAME_KEY_OK) != 0;
    sample.q = (keys & GAME_KEY_Q) != 0;
    sample.logo_aliases = skip_logo;
    Input_Latch(&sample);
}

// Runs one update without a VSync and returns the scene it requested,
// switching from the logo and between the title, the score browse and the
// music room, and
// running a scene pushed over the title first, as the driver does.
static SCENE M_Step(const uint16_t keys, const bool skip_logo)
{
    M_Sense(keys, skip_logo);
    const int requests = Fake_CallCount("Scene_Request");
    const int pops = Fake_CallCount("Scene_Pop");
    if (m_Top != nullptr) {
        m_Top->update();
    }
    if (Fake_CallCount("Scene_Pop") != pops) {
        m_Top = nullptr;
    }
    const int pushes = Fake_CallCount("Scene_Push");
    m_Scene->update();
    if (Fake_CallCount("Scene_Push") != pushes) {
        m_Top = M_Strategy(fake_Scene.last_push);
        CHECK(IS_OK(m_Top->begin(SCENE_TITLE)));
    }
    m_Saves += g_Program.run.save_settings;
    g_Program.run.save_settings = false;
    if (Fake_CallCount("Scene_Request") == requests) {
        return M_STAY;
    }
    const SCENE request = fake_Scene.last_request;
    if (request == SCENE_TITLE && m_Scene == &g_SceneLogo) {
        M_Switch(SCENE_TITLE, SCENE_LOGO);
    } else if (
        (request == SCENE_SCORE_BROWSE || request == SCENE_MUSIC_ROOM)
        && m_Scene == &g_SceneTitle) {
        M_Switch(request, SCENE_TITLE);
    } else if (request == SCENE_TITLE && m_Scene == &g_SceneScoreBrowse) {
        M_Switch(SCENE_TITLE, SCENE_SCORE_BROWSE);
    } else if (request == SCENE_TITLE && m_Scene == &g_SceneMusicRoom) {
        M_Switch(SCENE_TITLE, SCENE_MUSIC_ROOM);
    }
    return request;
}

// Runs one update after a VSync.
static SCENE M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Step(keys, false);
}

static TITLE_SAMPLE M_Sample(void)
{
    return Title_GetSample();
}

static bool M_InLogo(void)
{
    return m_Scene == &g_SceneLogo;
}

// Runs edges until the main menu takes input.
static void M_Menu(void)
{
    for (size_t i = 0; i < 1000 && !M_Sample().in_menu; i++) {
        Wait_VSync();
        const SCENE request = M_Step(0, M_InLogo());
        CHECK(request != SCENE_NONE && request != SCENE_GAMEPLAY);
    }
    CHECK(M_Sample().in_menu);
}

static void M_Init(FIXTURE *const f)
{
    TestPalette_Zero();
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    m_Saves = 0;
    TestVSync_Set(0, 0, 0);
    memset(f, 0, sizeof(*f));
    memset(&g_Program, 0, sizeof(g_Program));
    Arena_Init(&f->arena, "title scene", 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&f->arena);
    Video_Init(allocator);
    Text_InitRam();
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();
    Text_ConsoleInit(&g_Program.display.console, 0xe1);
    memset(&g_Settings, 0, sizeof(g_Settings));
    g_Settings.difficulty = DIFFICULTY_NORMAL;
    g_Settings.music = SETTINGS_MUSIC_FM;
    g_Settings.bombs = 3;
    g_Settings.lives = 2;
    Session_Init(&g_Program.run.session);
    TestSaves_Defaults(&g_Program.run.scores);
    // Without files, the title and the music room clear and fail to load.
    TestInit_Begin();
    CHECK(!Result_Ignore(g_SceneTitle.init()));
    CHECK(IS_OK(g_SceneOptions.init()));
    CHECK(!Result_Ignore(g_SceneMusicRoom.init()));
    TITLE_ASSETS *const assets = &g_Program.assets.title;
    BFNT *const logo = &g_Program.assets.logo;
    *logo = (BFNT) { .width = 64, .height = 16, .count = 16 };
    logo->pixels = Allocator_AllocZ(allocator, 64 * 16 * 16);
    const PICTURE image = { .view = { f->pixels[0], 16, 1 } };
    assets->menu.background = assets->background = image;
    for (size_t i = 0; i < TITLE_FLASH_COUNT; i++) {
        assets->flash[i] = image.view;
    }
    assets->menu.glyphs = &assets->gaiji;
    for (size_t i = 0; i < 2; i++) {
        g_Program.assets.scores.logo[i] =
            (PATTERN) { .size = 0x0210,
                        .data = Allocator_AllocZ(allocator, 160),
                        .storage_size = 160 };
    }
    M_Switch(SCENE_LOGO, SCENE_NONE);
}

static void M_Free(FIXTURE *const f)
{
    TestInit_End();
    Arena_Free(&f->arena);
}

// Gives the select its images.
static void M_Shots(FIXTURE *const f)
{
    SELECT_ASSETS *const shots = &g_Program.assets.select;
    shots->background.view = (PICTURE_VIEW) { f->pixels[0], 16, 2 };
    for (size_t i = 0; i < 3; i++) {
        shots->portraits[i] = shots->background.view;
    }
}

TEST(logo_title_and_menu_follow_the_clock_and_emit_audio_before_drawing)
{
    FIXTURE f;
    M_Init(&f);
    VSYNC_CLOCK clock = {};
    uint64_t ticks = 0;
    while (!M_Sample().in_menu && ticks < 800) {
        ticks++;
        if (VSync_Advance(&clock)) {
            Wait_VSync();
        }
        const SCENE request = M_Step(0, false);
        CHECK(request == M_STAY || request == SCENE_TITLE);
    }
    CHECK_EQ_INT(ticks, 693);
    CHECK_EQ_INT(g_WaitVSync->edges, 651);
    CHECK_EQ_INT(g_WaitVSync->count2, 189);
    CHECK_EQ_INT(g_Program.run.session.frame, 1);
    CHECK_EQ_STR(M_Audio(), "StopSong,LoadSong,ForceEffect,StartSong");
    CHECK_EQ_INT(
        Fake_GetReturn("Audio_ForceEffect:id", -1), SOUND_EFFECT_PILLAR);
    CHECK_EQ_INT(M_Sample().menu.selection, 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    M_Free(&f);
}

TEST(title_flashes_three_images_and_ends_on_the_menu_palette)
{
    FIXTURE f;
    M_Init(&f);
    for (size_t i = 0; i < 3; i++) {
        memset(f.pixels[i], (int)i + 5, sizeof(f.pixels[i]));
        g_Program.assets.title.flash[i] = (PICTURE_VIEW) { f.pixels[i], 16, 1 };
    }
    for (size_t i = 0; i < 16; i++) {
        g_Program.assets.title.menu.palette[i] =
            (GFX_COLOR) { (uint8_t)(i * 17), 34, 51, 255 };
    }
    for (size_t i = 0; i < 1000 && Fake_CallCount("Audio_ForceEffect") == 0;
         i++) {
        Wait_VSync();
        M_Step(0, M_InLogo());
    }
    for (size_t frame = 0; frame < 18; frame++) {
        CHECK_EQ_INT(g_Video->visible_page, 1 - frame % 2);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Palette->tone, frame % 3 == 0 ? 150 : 100);
        CHECK_EQ_INT(g_Video->pages[0][0], frame < 5 ? 5 : frame < 10 ? 6 : 7);
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(Fake_CallCount("Audio_ForceEffect"), 1);
    M_Menu();
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->palette[i].red, i * 17);
        CHECK_EQ_INT(g_Video->palette[i].green, 34);
        CHECK_EQ_INT(g_Video->palette[i].blue, 51);
    }
    M_Free(&f);
}

TEST(logo_skip_polls_after_two_waits_and_quit_observes_its_last_wait)
{
    FIXTURE f;
    M_Init(&f);
    M_Step(0, true);
    M_Step(0, false);
    CHECK(M_InLogo());
    Wait_VSync();
    M_Step(0, true);
    CHECK(M_InLogo());
    M_Edge(0);
    CHECK(M_InLogo());
    M_Menu();
    CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), M_STAY);
    CHECK(M_Sample().in_menu);
    CHECK_EQ_INT(M_Step(0, false), M_STAY);
    CHECK_EQ_INT(M_Edge(0), SCENE_NONE);
    CHECK(!M_Sample().in_menu);
    M_Free(&f);
}

TEST(logo_skip_resets_the_visible_page_for_title)
{
    FIXTURE f;
    M_Init(&f);
    for (size_t i = 0; i < 3; i++) {
        M_Edge(0);
    }
    Wait_VSync();
    M_Step(0, true);
    CHECK(!M_InLogo());
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_Free(&f);
}

TEST(logo_palette_advances_before_the_next_wait)
{
    FIXTURE f;
    M_Init(&f);
    g_Program.assets.logo.palette[1] = (GFX_COLOR) { 255, 255, 255, 255 };
    for (size_t i = 0; i < 6; i++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Video->palette[1].red, 17);
    M_Step(0, false);
    CHECK_EQ_INT(g_Video->palette[1].red, 17);
    M_Free(&f);
}

TEST(menu_requires_release_and_handles_up_then_down_independently)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    CHECK(M_Sample().menu.main_input);
    CHECK_EQ_INT(M_Edge(GAME_KEY_LEFT), M_STAY);
    CHECK(!M_Sample().menu.main_input);
    CHECK_EQ_INT(M_Sample().menu.idle_frame, 1);
    CHECK_EQ_INT(M_Edge(GAME_KEY_SHOT), M_STAY);
    CHECK_EQ_INT(M_Sample().menu.idle_frame, 2);
    M_Edge(0);
    CHECK(M_Sample().menu.main_input);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Sample().menu.selection, 2);
    CHECK_EQ_INT(M_Sample().menu.idle_frame, 1);
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 35), 0xc1);
    CHECK_EQ_INT(TestTram_Attribute(18 * 80 + 33), 0xe1);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Sample().menu.selection, 2);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_UP | GAME_KEY_DOWN), M_STAY);
    CHECK_EQ_INT(M_Sample().menu.selection, 2);
    M_Free(&f);
}

TEST(options_enter_after_the_menu_wait_and_return_after_their_own_wait)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    CHECK_EQ_INT(M_Sample().menu.selection, 3);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
    CHECK(M_Sample().menu.in_options);
    CHECK(!Options_GetSample().ready);
    M_Step(0, false);
    CHECK(!Options_GetSample().ready);
    M_Edge(GAME_KEY_OK);
    CHECK(Options_GetSample().ready);
    CHECK(!Options_GetSample().input);
    M_Edge(0);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Settings.difficulty, DIFFICULTY_HARD);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(!M_Sample().menu.in_options);
    CHECK_EQ_INT(M_Sample().menu.selection, 3);
    CHECK(!M_Sample().menu.main_ready);
    M_Step(0, false);
    CHECK(!M_Sample().menu.main_ready);
    M_Edge(0);
    CHECK(M_Sample().menu.main_ready);
    CHECK_EQ_INT(g_Settings.difficulty, DIFFICULTY_HARD);
    M_Free(&f);
}

TEST(score_viewer_holds_twenty_frames_then_resumes_with_zero_keys)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    const int32_t before = g_Program.run.session.frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_SCORE_BROWSE);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(g_Program.run.session.frame, before);
    M_Step(0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    for (int frame = 0; frame < 19; frame++) {
        CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), M_STAY);
        CHECK(!M_Sample().in_menu);
        CHECK_EQ_INT(g_Program.run.session.frame, before);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), SCENE_TITLE);
    CHECK(M_Sample().in_menu);
    CHECK_EQ_INT(g_Program.run.session.frame, before + 1);
    CHECK(!M_Sample().menu.main_ready);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(M_Sample().menu.main_ready);
    CHECK(!M_Sample().menu.main_input);
    M_Edge(0);
    CHECK(M_Sample().menu.main_input);
    CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), M_STAY);
    CHECK_EQ_INT(M_Edge(0), SCENE_NONE);
    M_Free(&f);
}

TEST(music_room_waits_for_release_and_keeps_playing_track_across_visits)
{
    FIXTURE f;
    M_Init(&f);
    uint8_t *const pixels =
        Allocator_AllocZ(Arena_Allocator(&f.arena), 640 * 400);
    g_Program.assets.music_room.background.view =
        (PICTURE_VIEW) { pixels, 640, 400 };
    g_Program.assets.title.menu.background.view =
        (PICTURE_VIEW) { pixels, 640, 400 };
    M_Menu();
    Fake_Reset();
    for (int i = 0; i < 3; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    CHECK_EQ_INT(M_Sample().menu.selection, 4);
    const int32_t before = g_Program.run.session.frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_MUSIC_ROOM);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_STR(M_Audio(), "");
    CHECK_EQ_INT(g_Program.run.session.frame, before);
    M_Step(0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_STR(M_Audio(), "LoadSong,LoadSong,StartSong");
    CHECK_EQ_INT(Fake_GetReturn("Audio_LoadSong:song", -1), MUSIC_STAGE0);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(g_Program.run.session.frame, before);
    CHECK_EQ_INT(M_Edge(0), SCENE_TITLE);
    CHECK(M_Sample().in_menu);
    CHECK_EQ_INT(g_Program.run.session.frame, before + 1);
    CHECK(!M_Sample().menu.main_ready);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_MUSIC_ROOM);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_STR(M_Audio(), "LoadSong,LoadSong,StartSong");
    M_Free(&f);
}

TEST(music_without_assets_fails_the_tick_through_the_program)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    for (int i = 0; i < 3; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_NONE);
    CHECK_EQ_INT(g_Program.run.request, TITLE_MENU_MUSIC);
    M_Free(&f);
}

TEST(start_and_extra_apply_the_delay_before_saving_and_observe_both_fades)
{
    for (int extra = 0; extra < 2; extra++) {
        FIXTURE f;
        M_Init(&f);
        M_Shots(&f);
        SESSION *const session = &g_Program.run.session;
        for (uint8_t shot = 0; shot < 3; shot++) {
            CHECK_EQ_INT(
                Saves_RecordClear(&g_Program.run.scores, shot, false, 0), shot);
        }
        M_Switch(SCENE_LOGO, SCENE_NONE);
        M_Menu();
        if (extra != 0) {
            M_Edge(GAME_KEY_DOWN);
            M_Edge(0);
        }
        session->stage = 7;
        session->score = 123;
        session->shot_type = 2;
        const int32_t frame = session->frame;
        CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
        CHECK(!M_Sample().in_menu);
        CHECK_EQ_INT(
            Fake_GetReturn("Audio_ForceEffect:id", -1), SOUND_EFFECT_ITEM);
        CHECK_EQ_INT(session->stage, 7);
        for (int i = 0; i < 19; i++) {
            M_Edge(GAME_KEY_OK);
            CHECK_EQ_INT(m_Saves, 0);
        }
        M_Edge(0);
        CHECK_EQ_INT(m_Saves, 1);
        CHECK_EQ_INT(session->stage, extra != 0 ? 5 : 0);
        CHECK_EQ_INT(session->rank, extra != 0 ? 4 : 1);
        CHECK_EQ_INT(session->score, 0);
        CHECK_EQ_INT(session->shot_type, 1);
        CHECK_EQ_INT(session->bombs, extra != 0 ? 1 : 3);
        CHECK_EQ_INT(session->lives, 2);
        for (int i = 0; i < 35; i++) {
            M_Edge(0);
        }
        CHECK_EQ_INT(g_Palette->tone, 100);
        M_Edge(GAME_KEY_OK);
        CHECK_EQ_INT(session->frame, frame);
        for (int i = 0; i < 17; i++) {
            CHECK_EQ_INT(M_Edge(0), M_STAY);
        }
        Fake_Reset();
        CHECK_EQ_INT(M_Edge(0), SCENE_GAMEPLAY);
        CHECK_EQ_STR(M_Audio(), "FadeSong");
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(m_Saves, 1);
        M_Free(&f);
    }
}

TEST(program_return_resets_the_display_for_the_title)
{
    FIXTURE f;
    M_Init(&f);
    Fake_Reset();
    TestVSync_Set(900, 901, 0);
    Video_ShowPage(1);
    Video_AccessPage(1);
    Video_SetSplit(23, 15080, 8);
    M_Switch(SCENE_TITLE, SCENE_GAMEPLAY);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
    CHECK_EQ_INT(g_WaitVSync->edges, 901);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 400);
    CHECK_EQ_INT(g_Video->first_address, 0);
    CHECK_EQ_INT(g_Video->second_address, 0);
    CHECK_EQ_STR(M_Audio(), "StopSong");
    M_Free(&f);
}

// Idles at the menu until the demo starts and returns its number.
static int8_t M_IdleDemo(void)
{
    M_Menu();
    for (unsigned edge = 0; edge < 1000; edge++) {
        if (M_Edge(0) == SCENE_GAMEPLAY) {
            return g_Program.run.session.demo_num;
        }
    }
    return 0;
}

TEST(demo_return_browses_the_scores_before_the_title_keeping_the_counters)
{
    FIXTURE f;
    M_Init(&f);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    TestVSync_Set(0, 0, 400);
    Palette_SetTone(0);
    Fake_Reset();
    M_Switch(SCENE_SCORE_BROWSE, SCENE_GAMEPLAY);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (unsigned edge = 0; edge < 371; edge++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_WaitVSync->count2, 371);
    CHECK_EQ_INT(g_WaitVSync->edges, 771);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_STR(M_Audio(), "");
    M_Menu();
    CHECK_EQ_STR(M_Audio(), "ForceEffect");
    M_Free(&f);
}

TEST(demo_rotation_follows_the_last_demo_and_restarts_after_a_game)
{
    FIXTURE f;
    M_Init(&f);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    M_Switch(SCENE_SCORE_BROWSE, SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 2);
    M_Switch(SCENE_SCORE_BROWSE, SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 3);
    M_Switch(SCENE_SCORE_BROWSE, SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    g_Program.run.session.demo_num = 0;
    M_Switch(SCENE_TITLE, SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    M_Free(&f);
}

TEST(demo_return_keeps_held_keys_locked_until_release_and_discards_exit_key)
{
    FIXTURE f;
    M_Init(&f);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    M_Sense(GAME_KEY_CANCEL, false);
    TestVSync_Set(0, 0, 0);
    Fake_Reset();
    M_Switch(SCENE_SCORE_BROWSE, SCENE_GAMEPLAY);
    for (unsigned edge = 0; edge < 3; edge++) {
        M_Edge(GAME_KEY_CANCEL);
        CHECK(!M_Sample().in_menu);
    }
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    for (unsigned edge = 0; edge < 20; edge++) {
        M_Edge(GAME_KEY_CANCEL);
    }
    CHECK_EQ_INT(g_WaitVSync->count2, 25);
    CHECK_EQ_STR(M_Audio(), "");
    M_Menu();
    CHECK_EQ_STR(M_Audio(), "ForceEffect");
    M_Free(&f);
}

TEST(unreleased_keys_allow_the_idle_demo)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    for (size_t i = 0; i < 641; i++) {
        CHECK_EQ_INT(M_Edge(GAME_KEY_Q), M_STAY);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_Q), SCENE_GAMEPLAY);
    CHECK_EQ_INT(g_Program.run.session.demo_num, 1);
    CHECK_EQ_INT(M_Sample().menu.idle_frame, 641);
    M_Free(&f);
}

TEST(program_return_refreshes_unlock_from_exact_score_markers)
{
    FIXTURE f;
    M_Init(&f);
    HIGH_SCORES *const scores = &g_Program.run.scores;
    CHECK_EQ_INT(Saves_RecordClear(scores, 0, false, 0), 0);
    CHECK_EQ_INT(Saves_RecordClear(scores, 1, false, 0), 1);
    CHECK_EQ_INT(Saves_RecordClear(scores, 2, false, 1), -1);
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Sample().menu.selection, 2);
    CHECK_EQ_INT(Saves_RecordClear(scores, 2, false, 0), 2);
    M_Edge(0);
    M_Edge(GAME_KEY_UP);
    CHECK_EQ_INT(M_Sample().menu.selection, 0);
    M_Switch(SCENE_TITLE, SCENE_GAMEPLAY);
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(M_Sample().menu.selection, 1);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
    CHECK(!M_Sample().in_menu);
    CHECK_EQ_INT(Fake_GetReturn("Audio_ForceEffect:id", -1), SOUND_EFFECT_ITEM);
    M_Free(&f);
}

TEST(menu_clear_uses_live_console_state)
{
    FIXTURE f;
    M_Init(&f);
    TestTram_Fill(0x99, 0x99);
    TRAM_CONSOLE console;
    Text_ConsoleInit(&console, 0xc1);
    console.cursor_visible = console.system_line_visible = false;
    console.cursor_column = 61;
    console.cursor_row = 19;
    Menu_Clear(&console, 5);
    CHECK_EQ_INT(console.cursor_column, 0);
    CHECK_EQ_INT(console.cursor_row, 0);
    CHECK(!console.cursor_visible && !console.system_line_visible);
    CHECK_EQ_INT(TestTram_Attribute(0), 0xc1);
    CHECK_EQ_INT(TestTram_Attribute(1999), 0xc1);
    CHECK_EQ_INT(TestTram_Attribute(2000), 0x99);
    M_Free(&f);
}
