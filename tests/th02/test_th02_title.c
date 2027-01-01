#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_init.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_saves.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/assets/loaders/saves.h"
#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/high_scores.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/high_scores.h"
#include "th02/scenes/logo.h"
#include "th02/scenes/music_room.h"
#include "th02/scenes/opening.h"
#include "th02/scenes/options.h"
#include "th02/scenes/select.h"
#include "th02/scenes/title.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/arena.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "pc98/zun/menu.h"

#include <string.h>

// Marks an update that requested no scene.
#define M_STAY ((SCENE_EVENT) - 2)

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
    case SCENE_OPENING:
        return &g_SceneOpening;
    case SCENE_HIGH_SCORES:
        return &g_SceneHighScores;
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

// Begins scene, as the driver would switch to it from from: its enter hook
// restarts the VSync counters unless from is one of OP's own scenes.
static void M_Switch(const SCENE scene, const SCENE from)
{
    m_Top = nullptr;
    fake_Scene.stack.scenes[0] = scene;
    fake_Scene.stack.depth = 1;
    m_Scene = M_Strategy(scene);
    const bool opening = from == SCENE_OPENING || from == SCENE_TITLE
        || from == SCENE_MUSIC_ROOM || from == SCENE_HIGH_SCORES
        || from == SCENE_OPTIONS || from == SCENE_SELECT;
    if (!opening) {
        Wait_BeginProgram();
    }
    CHECK(IS_OK(m_Scene->begin(from)));
}

// Begins scene over the title, as the driver would push it.
static void M_Push(const SCENE scene)
{
    fake_Scene.stack.scenes[1] = scene;
    fake_Scene.stack.depth = 2;
    m_Top = M_Strategy(scene);
    CHECK(IS_OK(m_Top->begin(SCENE_TITLE)));
}

// Begins OP again from from, as the driver would through the opening.
static void M_Return(const SCENE from)
{
    M_Switch(SCENE_OPENING, from);
    M_Switch(
        fake_Scene.event == SCENE_EVENT_OPEN_SCORES //
            ? SCENE_HIGH_SCORES
            : SCENE_TITLE,
        SCENE_OPENING);
}

// Updates scene; returns the event it notified, or M_STAY.
static SCENE_EVENT M_Update(const SCENE_STRATEGY *const scene)
{
    const int notifies = Fake_CallCount("Scene_Notify");
    scene->update();
    return Fake_CallCount("Scene_Notify") != notifies //
        ? fake_Scene.event
        : M_STAY;
}

// Joins the fake's Audio_ calls, MusicOn and MidiPossible queries left out.
static const char *M_Audio(void)
{
    static char out[256];
    out[0] = '\0';
    for (int i = 0; Fake_CallAt(i) != nullptr; i++) {
        const char *const name = Fake_CallAt(i);
        if (strncmp(name, "Audio_", 6) == 0
            && strcmp(name, "Audio_IsMusicOn") != 0
            && strcmp(name, "Audio_IsMidiPossible") != 0) {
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
    sample.quit = (keys & GAME_KEY_QUIT) != 0;
    sample.skip_logo_1 = skip_logo;
    Input_Store(&sample);
}

// Runs one update without a VSync and returns the event that it notified,
// switching from the logo and between the title, the score browse and the
// music room, and running a scene pushed over the title first, as the
// driver does.
static SCENE_EVENT M_Step(const uint16_t keys, const bool skip_logo)
{
    M_Sense(keys, skip_logo);
    SCENE_EVENT request = M_STAY;
    if (m_Top != nullptr) {
        request = M_Update(m_Top);
        if (request == SCENE_EVENT_DONE) {
            m_Top = nullptr;
            fake_Scene.stack.depth = 1;
            request = M_STAY;
        }
    }
    const int saves = Fake_CallCount("Host_RequestSaveSettings");
    const SCENE_EVENT event = M_Update(m_Scene);
    if (event == SCENE_EVENT_OPEN_OPTIONS) {
        M_Push(SCENE_OPTIONS);
    } else if (event == SCENE_EVENT_OPEN_SELECT) {
        M_Push(SCENE_SELECT);
    } else if (event != M_STAY) {
        request = event;
    }
    m_Saves += Fake_CallCount("Host_RequestSaveSettings") - saves;
    if (request == SCENE_EVENT_LOGO_END && m_Scene == &g_SceneLogo) {
        M_Switch(SCENE_TITLE, SCENE_LOGO);
    } else if (request == SCENE_EVENT_OPEN_SCORES && m_Scene == &g_SceneTitle) {
        M_Switch(SCENE_HIGH_SCORES, SCENE_TITLE);
    } else if (
        request == SCENE_EVENT_OPEN_MUSIC_ROOM && m_Scene == &g_SceneTitle) {
        M_Switch(SCENE_MUSIC_ROOM, SCENE_TITLE);
    } else if (request == SCENE_EVENT_DONE && m_Scene == &g_SceneHighScores) {
        M_Switch(SCENE_TITLE, SCENE_HIGH_SCORES);
    } else if (request == SCENE_EVENT_DONE && m_Scene == &g_SceneMusicRoom) {
        M_Switch(SCENE_TITLE, SCENE_MUSIC_ROOM);
    }
    return request;
}

// Runs one update after a VSync.
static SCENE_EVENT M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Step(keys, false);
}

// Returns whether the menu runs, its main page or the options over it.
static bool M_InMenu(void)
{
    return (g_Menu->page == MENU_PAGE_MAIN && !g_Menu->suspended)
        || g_Menu->page == MENU_PAGE_OPTIONS;
}

// Returns the gate of page while it shows, as the replay records it.
static MENU_GATE M_Gate(const MENU_PAGE page)
{
    return g_Menu->page == page ? g_Menu->gates[page] : (MENU_GATE) {};
}

static bool M_InLogo(void)
{
    return m_Scene == &g_SceneLogo;
}

// Runs edges until the main menu takes input.
static void M_Menu(void)
{
    for (size_t i = 0; i < 1000 && !M_InMenu(); i++) {
        Wait_VSync();
        const SCENE_EVENT request = M_Step(0, M_InLogo());
        CHECK(request != SCENE_EVENT_SHUTDOWN && request != SCENE_EVENT_START);
    }
    CHECK(M_InMenu());
}

static void M_Init(FIXTURE *const f)
{
    TestPalette_Zero();
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    m_Saves = 0;
    TestVSync_Set(0, 0, 0);
    memset(f, 0, sizeof(*f));
    Arena_Create(&f->arena, "title scene", 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&f->arena);
    Video_Init(allocator);
    TestTram_Init();
    Draw_ClipReset();
    Palette_Bind(Video_SetDac);
    Menu_SetStrategy(&g_TitleMenu);
    Text_InitConsole(0xe1);
    Settings_Set(&(SETTINGS) {
        .difficulty = DIFFICULTY_NORMAL,
        .music = SETTINGS_MUSIC_FM,
        .bombs = 3,
        .lives = 2,
    });
    Session_Init();
    TestSaves_InitScores(nullptr);
    TestInit_Begin();
    CHECK(IS_OK(g_SceneTitle.init()));
    CHECK(IS_OK(g_SceneMusicRoom.init()));
    TITLE_ASSETS *const assets = &fake_Assets.title;
    BFNT *const logo = &fake_Assets.logo;
    *logo = (BFNT) { .width = 64, .height = 16, .count = 16 };
    logo->pixels = Allocator_AllocZ(allocator, 64 * 16 * 16);
    const PICTURE image = { .view = { f->pixels[0], 16, 1 } };
    assets->menu_background = assets->background = image;
    for (size_t i = 0; i < TITLE_FLASH_COUNT; i++) {
        assets->flash[i] = image.view;
    }
    assets->glyphs = assets->gaiji;
    for (size_t i = 0; i < HIGH_SCORES_DATE_GLYPHS; i++) {
        fake_Assets.scores.dates[i] =
            TestTram_Glyph((uint16_t)(HIGH_SCORES_DATE_FIRST + i), false);
    }
    for (size_t i = 0; i < 2; i++) {
        fake_Assets.scores.logo[i] = (PATTERN) {
            .size = 0x0210,
            .data = Allocator_AllocZ(allocator, 160),
            .storage_size = 160,
        };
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
    SELECT_ASSETS *const shots = &fake_Assets.select;
    shots->background.view = (PICTURE_VIEW) { f->pixels[0], 16, 2 };
    for (size_t i = 0; i < 3; i++) {
        shots->portraits[i] = shots->background.view;
    }
}

TEST(logo_title_and_menu_follow_the_clock_and_emit_audio_before_drawing)
{
    FIXTURE f;
    M_Init(&f);
    uint64_t ticks = 0;
    while (!M_InMenu() && ticks < 800) {
        ticks++;
        if (Wait_HostTick()) {
            Wait_VSync();
        }
        const SCENE_EVENT request = M_Step(0, false);
        CHECK(request == M_STAY || request == SCENE_EVENT_LOGO_END);
    }
    CHECK_EQ_INT(ticks, 693);
    CHECK_EQ_INT(g_WaitVSync->edges, 651);
    CHECK_EQ_INT(g_WaitVSync->count2, 189);
    CHECK_EQ_INT(g_Session->frame, 1);
    CHECK_EQ_STR(
        M_Audio(), "StopSong,PlayMidiInit,LoadFmSong,ForceEffect,StartSong");
    CHECK_EQ_INT(
        Fake_GetReturn("Audio_ForceEffect:id", -1), AUDIO_EFFECT_PILLAR);
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    M_Free(&f);
}

TEST(title_flashes_three_images_and_ends_on_the_menu_palette)
{
    FIXTURE f;
    M_Init(&f);
    for (size_t i = 0; i < 3; i++) {
        memset(f.pixels[i], (int)i + 5, sizeof(f.pixels[i]));
        fake_Assets.title.flash[i] = (PICTURE_VIEW) { f.pixels[i], 16, 1 };
    }
    for (size_t i = 0; i < 16; i++) {
        fake_Assets.title.menu_palette[i] =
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
    CHECK(M_InMenu());
    CHECK_EQ_INT(M_Step(0, false), M_STAY);
    CHECK_EQ_INT(M_Edge(0), SCENE_EVENT_SHUTDOWN);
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
    CHECK(!M_InMenu());
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_Free(&f);
}

TEST(logo_palette_advances_before_the_next_wait)
{
    FIXTURE f;
    M_Init(&f);
    fake_Assets.logo.palette[1] = (GFX_COLOR) { 255, 255, 255, 255 };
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
    CHECK(M_Gate(MENU_PAGE_MAIN).input_allowed);
    CHECK_EQ_INT(M_Edge(GAME_KEY_LEFT), M_STAY);
    CHECK(!M_Gate(MENU_PAGE_MAIN).input_allowed);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    CHECK_EQ_INT(M_Edge(GAME_KEY_SHOT), M_STAY);
    CHECK_EQ_INT(g_Menu->idle_frame, 2);
    M_Edge(0);
    CHECK(M_Gate(MENU_PAGE_MAIN).input_allowed);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
    CHECK_EQ_INT(g_Menu->idle_frame, 1);
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 35), 0xc1);
    CHECK_EQ_INT(TestTram_Attribute(18 * 80 + 33), 0xe1);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_UP | GAME_KEY_DOWN), M_STAY);
    CHECK_EQ_INT(g_Menu->selection, 2);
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
    CHECK_EQ_INT(g_Menu->selection, 3);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
    CHECK(g_Menu->page == MENU_PAGE_OPTIONS);
    CHECK(!M_Gate(MENU_PAGE_OPTIONS).drawn);
    M_Step(0, false);
    CHECK(!M_Gate(MENU_PAGE_OPTIONS).drawn);
    M_Edge(GAME_KEY_OK);
    CHECK(M_Gate(MENU_PAGE_OPTIONS).drawn);
    CHECK(!M_Gate(MENU_PAGE_OPTIONS).input_allowed);
    M_Edge(0);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_HARD);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(g_Menu->page != MENU_PAGE_OPTIONS);
    CHECK_EQ_INT(g_Menu->selection, 3);
    CHECK(!M_Gate(MENU_PAGE_MAIN).drawn);
    M_Step(0, false);
    CHECK(!M_Gate(MENU_PAGE_MAIN).drawn);
    M_Edge(0);
    CHECK(M_Gate(MENU_PAGE_MAIN).drawn);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_HARD);
    M_Free(&f);
}

TEST(score_viewer_holds_twenty_frames_then_resumes_with_zero_keys)
{
    FIXTURE f;
    M_Init(&f);
    M_Menu();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    const int32_t before = g_Session->frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_EVENT_OPEN_SCORES);
    CHECK(!M_InMenu());
    CHECK_EQ_INT(g_Session->frame, before);
    M_Step(0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    for (int frame = 0; frame < 19; frame++) {
        CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), M_STAY);
        CHECK(!M_InMenu());
        CHECK_EQ_INT(g_Session->frame, before);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), SCENE_EVENT_DONE);
    CHECK(M_InMenu());
    CHECK_EQ_INT(g_Session->frame, before + 1);
    CHECK(!M_Gate(MENU_PAGE_MAIN).drawn);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(M_Gate(MENU_PAGE_MAIN).drawn);
    CHECK(!M_Gate(MENU_PAGE_MAIN).input_allowed);
    M_Edge(0);
    CHECK(M_Gate(MENU_PAGE_MAIN).input_allowed);
    CHECK_EQ_INT(M_Edge(GAME_KEY_CANCEL), M_STAY);
    CHECK_EQ_INT(M_Edge(0), SCENE_EVENT_SHUTDOWN);
    M_Free(&f);
}

TEST(music_room_waits_for_release_and_keeps_playing_track_across_visits)
{
    FIXTURE f;
    M_Init(&f);
    uint8_t *const pixels =
        Allocator_AllocZ(Arena_Allocator(&f.arena), 640 * 400);
    fake_Assets.music_room.background.view =
        (PICTURE_VIEW) { pixels, 640, 400 };
    fake_Assets.title.menu_background.view =
        (PICTURE_VIEW) { pixels, 640, 400 };
    M_Menu();
    Fake_Reset();
    for (int i = 0; i < 3; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Menu->selection, 4);
    const int32_t before = g_Session->frame;
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_EVENT_OPEN_MUSIC_ROOM);
    CHECK(!M_InMenu());
    CHECK_EQ_STR(M_Audio(), "");
    CHECK_EQ_INT(g_Session->frame, before);
    M_Step(0, false);
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_STR(M_Audio(), "LoadMidiSong,LoadFmSong,StartSong");
    CHECK_EQ_INT(Fake_GetReturn("Audio_LoadSong:song", -1), MUSIC_STAGE0);
    M_Edge(0);
    M_Edge(GAME_KEY_CANCEL);
    CHECK(!M_InMenu());
    CHECK_EQ_INT(g_Session->frame, before);
    CHECK_EQ_INT(M_Edge(0), SCENE_EVENT_DONE);
    CHECK(M_InMenu());
    CHECK_EQ_INT(g_Session->frame, before + 1);
    CHECK(!M_Gate(MENU_PAGE_MAIN).drawn);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), SCENE_EVENT_OPEN_MUSIC_ROOM);
    CHECK(!M_InMenu());
    CHECK_EQ_STR(M_Audio(), "LoadMidiSong,LoadFmSong,StartSong");
    M_Free(&f);
}

TEST(start_and_extra_apply_the_delay_before_saving_and_observe_both_fades)
{
    for (int extra = 0; extra < 2; extra++) {
        FIXTURE f;
        M_Init(&f);
        M_Shots(&f);
        const SESSION *const session = g_Session;
        for (uint8_t shot = 0; shot < 3; shot++) {
            HighScores_MarkClear(shot, false);
        }
        M_Switch(SCENE_LOGO, SCENE_NONE);
        M_Menu();
        if (extra != 0) {
            M_Edge(GAME_KEY_DOWN);
            M_Edge(0);
        }
        TestSession_Set((SESSION) {
            .stage = 7,
            .score = 123,
            .shot_type = 2,
            .frame = session->frame,
        });
        const int32_t frame = session->frame;
        CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
        CHECK(!M_InMenu());
        CHECK_EQ_INT(
            Fake_GetReturn("Audio_ForceEffect:id", -1), AUDIO_EFFECT_ITEM);
        CHECK_EQ_INT(session->stage, 7);
        for (int i = 0; i < 19; i++) {
            M_Edge(GAME_KEY_OK);
            CHECK_EQ_INT(m_Saves, 0);
        }
        M_Edge(0);
        CHECK_EQ_INT(m_Saves, 1);
        CHECK_EQ_INT(session->stage, extra != 0 ? 5 : 0);
        CHECK_EQ_INT(session->difficulty, extra != 0 ? 4 : 1);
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
        CHECK_EQ_INT(M_Edge(0), SCENE_EVENT_START);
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
    M_Return(SCENE_GAMEPLAY);
    CHECK(!M_InMenu());
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_WaitVSync->count2, 0);
    CHECK_EQ_INT(g_WaitVSync->edges, 901);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 400);
    CHECK_EQ_INT(g_Video->first_address, 0);
    CHECK_EQ_INT(g_Video->second_address, 0);
    CHECK_EQ_STR(M_Audio(), "StopSong,PlayMidiInit");
    M_Free(&f);
}

// Idles at the menu until the demo starts and returns its number.
static int8_t M_IdleDemo(void)
{
    M_Menu();
    for (unsigned edge = 0; edge < 1000; edge++) {
        if (M_Edge(0) == SCENE_EVENT_START) {
            return g_Session->demo_num;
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
    M_Return(SCENE_GAMEPLAY);
    CHECK(!M_InMenu());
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
    M_Return(SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 2);
    M_Return(SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 3);
    M_Return(SCENE_GAMEPLAY);
    CHECK_EQ_INT(M_IdleDemo(), 1);
    SESSION session = *g_Session;
    session.demo_num = 0;
    TestSession_Set(session);
    M_Return(SCENE_GAMEPLAY);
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
    M_Return(SCENE_GAMEPLAY);
    for (unsigned edge = 0; edge < 3; edge++) {
        M_Edge(GAME_KEY_CANCEL);
        CHECK(!M_InMenu());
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
        CHECK_EQ_INT(M_Edge(GAME_KEY_QUIT), M_STAY);
    }
    CHECK_EQ_INT(M_Edge(GAME_KEY_QUIT), SCENE_EVENT_START);
    CHECK_EQ_INT(g_Session->demo_num, 1);
    CHECK_EQ_INT(g_Menu->idle_frame, 641);
    M_Free(&f);
}

TEST(program_return_refreshes_unlock_from_exact_score_markers)
{
    FIXTURE f;
    M_Init(&f);
    HighScores_MarkClear(0, false);
    HighScores_MarkClear(1, false);
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 2);
    HighScores_MarkClear(2, false);
    M_Edge(0);
    M_Edge(GAME_KEY_UP);
    CHECK_EQ_INT(g_Menu->selection, 0);
    M_Return(SCENE_GAMEPLAY);
    M_Menu();
    M_Edge(0);
    M_Edge(GAME_KEY_DOWN);
    CHECK_EQ_INT(g_Menu->selection, 1);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK), M_STAY);
    CHECK(!M_InMenu());
    CHECK_EQ_INT(Fake_GetReturn("Audio_ForceEffect:id", -1), AUDIO_EFFECT_ITEM);
    M_Free(&f);
}
