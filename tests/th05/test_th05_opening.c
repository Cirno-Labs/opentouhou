#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/opening.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/main_menu.h"
#include "th05/scene.h"
#include "th05/scenes/logo.h"
#include "th05/scenes/music_room.h"
#include "th05/scenes/opening.h"
#include "th05/scenes/setup.h"
#include "th05/scenes/title.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/arena.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "pc98/zun/palette.h"

// What the scenes asked the driver for that it does not run.
typedef struct {
    bool quit;
    bool demo;
} OPENING_EVENTS;

static OPENING_EVENTS m_Events;
static SESSION *m_Session;
// The open scenes, bottom first, as the driver keeps them.
static SCENE m_Stack[3] = { SCENE_OPENING };
static int32_t m_Depth = 1;

// Returns the strategy of a scene.
static const SCENE_STRATEGY *M_Strategy(const SCENE scene)
{
    switch (scene) {
    case SCENE_OPENING:
        return &g_SceneOpening;
    case SCENE_SETUP:
        return &g_SceneSetup;
    case SCENE_LOGO:
        return &g_SceneLogo;
    case SCENE_TITLE:
        return &g_SceneTitle;
    default:
        CHECK(false);
        return nullptr;
    }
}

bool Scene_IsOpen(const SCENE scene)
{
    for (int32_t i = 0; i < m_Depth; i++) {
        if (m_Stack[i] == scene) {
            return true;
        }
    }
    return false;
}

static void M_Push(const SCENE scene)
{
    CHECK(m_Depth < 3);
    const SCENE from = m_Stack[m_Depth - 1];
    m_Stack[m_Depth++] = scene;
    const SCENE_STRATEGY *const strategy = M_Strategy(scene);
    if (strategy != nullptr) {
        CHECK(Result_Ignore(strategy->begin(from)));
    }
}

// Closes the top scene.
static void M_Return(void)
{
    CHECK(m_Depth > 1);
    const SCENE_STRATEGY *const strategy = M_Strategy(m_Stack[--m_Depth]);
    if (strategy != nullptr) {
        strategy->end(SCENE_NONE);
    }
}

// Ends every open scene, top first, for next.
static void M_Switch(const SCENE next)
{
    while (m_Depth > 1) {
        const SCENE_STRATEGY *const strategy = M_Strategy(m_Stack[--m_Depth]);
        if (strategy != nullptr) {
            strategy->end(next);
        }
    }
    g_SceneOpening.end(next);
}

void Scene_Notify(const SCENE_EVENT event)
{
    switch (event) {
    case SCENE_EVENT_OPEN_SETUP:
        M_Push(SCENE_SETUP);
        break;
    case SCENE_EVENT_OPEN_LOGO:
        M_Push(SCENE_LOGO);
        break;
    case SCENE_EVENT_OPEN_TITLE:
        M_Push(SCENE_TITLE);
        break;
    case SCENE_EVENT_DONE:
        M_Return();
        break;
    case SCENE_EVENT_SHUTDOWN:
        m_Events.quit = true;
        break;
    case SCENE_EVENT_START:
        m_Events.demo = true;
        break;
    default:
        CHECK(false);
    }
}

typedef struct {
    ARENA arena;
    OPENING_ASSETS *assets;
    SESSION *session;
    SETTINGS saved;
} FIXTURE;

static AUDIO m_Audio;

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static unsigned m_AudioBegins;
static unsigned m_AudioEnds;
static unsigned m_ScoreBegins;
static unsigned m_ScoreEnds;
static unsigned m_Scans;
static unsigned m_Stops;
static unsigned m_Starts;
static unsigned m_LogoLoads;
static unsigned m_MenuLoads;
static uint16_t m_Measure;
static bool m_FailAudio;
static int8_t m_Fade;

bool Audio_IsMusicOn(void)
{
    return m_Audio.music != MUSIC_OFF;
}

bool Audio_AreEffectsOn(void)
{
    return m_Audio.effects != EFFECTS_OFF;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    FAIL_IF(!Str_EqualIgnoreCase(name, "op"), "Unexpected song %s", name);
    *out = MUSIC_OP;
    return OK;
}

void Audio_FadeSong(const int8_t speed)
{
    m_Fade = speed;
}

RESULT Audio_Configure(const SETTINGS *const settings)
{
    m_Audio.music = (MUSIC_MODE)settings->music;
    m_Audio.effects = (EFFECTS_MODE)settings->sound_effects;
    return OK;
}

RESULT Audio_BeginProcess(
    const PROGRAM_KIND program, const SETTINGS *const settings)
{
    CHECK_EQ_INT(program, PROGRAM_OPENING);
    m_AudioBegins++;
    FAIL_IF(m_FailAudio, "Synthetic opening sound failure");
    return Audio_Configure(settings);
}

void Audio_EndProcess(void)
{
    m_AudioEnds++;
}

static bool m_MusicRoomProcess;

void MusicRoom_BeginProcess(void)
{
    CHECK(!m_MusicRoomProcess);
    m_MusicRoomProcess = true;
}

void MusicRoom_EndProcess(void)
{
    m_MusicRoomProcess = false;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    if (song == MUSIC_LOGO) {
        m_LogoLoads++;
    } else {
        CHECK_EQ_INT(song, MUSIC_OP);
        m_MenuLoads++;
    }
}

void Audio_StartSong(void)
{
    m_Starts++;
}

void Audio_StopSong(void)
{
    m_Stops++;
}

uint16_t Audio_GetSongMeasure(void)
{
    return m_Measure;
}

void Audio_ResetEffects(void)
{
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
}

void Audio_UpdateEffects(void)
{
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
    Audio_ResetEffects();
    Audio_PlayEffect(id);
    Audio_UpdateEffects();
}

void HighScores_BeginProcess(const PROGRAM_KIND program)
{
    CHECK_EQ_INT(program, PROGRAM_OPENING);
    m_ScoreBegins++;
}

void HighScores_EndProcess(void)
{
    m_ScoreEnds++;
}

void HighScores_ReadClearData(void)
{
    m_Scans++;
}

static void M_Bank(
    FIXTURE *const f, SPRITE_BANK *const bank, const uint16_t width,
    const uint16_t count, const CDG_LAYOUT layout)
{
    bank->width = width;
    bank->height = 16;
    bank->count = count;
    bank->layout = layout;
    SPRITE_PIXEL *const pixels =
        Arena_AllocArrZ(&f->arena, (size_t)width * 16 * count, sizeof(*pixels));
    for (size_t i = 0; i < count; i++) {
        pixels[i * width * 16].mask = true;
        pixels[i * width * 16].color = 2;
    }
    bank->pixels = pixels;
}

static void M_Init(
    FIXTURE *const f, const bool setup_complete, const bool logo_shown,
    const uint8_t demo)
{
    memset(f, 0, sizeof(*f));
    m_Session = TestSession_Edit();
    m_Depth = 1;
    f->saved = *g_Settings;
    Arena_Create(&f->arena, "authored opening fixture", 2 * 1024 * 1024);
    f->assets = Arena_AllocZ(&f->arena, sizeof(*f->assets));
    PI_IMAGE *const background = &f->assets->title.background;
    background->width = 640;
    background->height = 400;
    background->pixels = Arena_Alloc(&f->arena, VIDEO_VISIBLE_SIZE);
    memset(background->pixels, 6, VIDEO_VISIBLE_SIZE);
    for (size_t color = 0; color < 16; color++) {
        background->palette[color] = (GFX_COLOR) {
            color * 17,
            (15 - color) * 17,
            255,
            255,
        };
        f->assets->score_labels.palette[color] =
            (GFX_COLOR) { 77, 88, 99, 255 };
    }
    f->assets->score_labels.has_palette = true;
    for (size_t cel = 0; cel < 8; cel++) {
        f->assets->title.slides[cel] = *background;
        f->assets->title.slides[cel].height = 122;
    }
    f->assets->setup.picture = *background;
    f->assets->logo.picture = *background;
    BFNT *const windows = &f->assets->setup.windows;
    windows->width = windows->height = 16;
    windows->count = 9;
    windows->bits_per_pixel = 4;
    uint8_t *const patterns = Arena_Alloc(&f->arena, 20 * 256);
    memset(patterns, 7, 20 * 256);
    windows->pixels = patterns;
    for (size_t bank = 0; bank < 4; bank++) {
        f->assets->logo.fireworks[bank] = *windows;
        f->assets->logo.fireworks[bank].count = 5;
    }
    M_Bank(f, &f->assets->menu.numerals, 96, 10, CDG_ALPHA);
    M_Bank(f, &f->assets->menu.labels, 96, 25, CDG_ALPHA);
    M_Bank(f, &f->assets->menu.cursors, 32, 2, CDG_ALPHA_COLORS);
    f->assets->gaiji[1].rows[0] = 0x8000;
    f->assets->gaiji[1].advance = 16;
    const SETTINGS settings = {
        .difficulty = 3,
        .lives = 3,
        .bombs = 2,
        .music = 0,
        .sound_effects = 1,
        .turbo = true,
        .setup_complete = setup_complete,
    };
    Settings_Set(&settings);
    Session_Init();
    f->session = TestSession_Edit();
    f->session->logo_shown = logo_shown;
    f->session->demo = demo;
    Wait_BeginApplication();
    Wait_BeginProgram();
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Menu_SetStrategy(&g_MainMenu);
    Text_InitRam();
    memset(&m_Audio, 0, sizeof(m_Audio));
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_AudioBegins = m_AudioEnds = m_ScoreBegins = m_ScoreEnds = m_Scans = 0;
    m_Stops = m_Starts = m_LogoLoads = m_MenuLoads = 0;
    m_Measure = 0;
    m_FailAudio = false;
}

static void M_End(FIXTURE *const f)
{
    M_Switch(SCENE_NONE);
    g_SceneOpening.end(SCENE_NONE);
    Arena_Free(&f->arena);
    Text_ShutdownRam();
    Video_Shutdown();
    Settings_Set(&f->saved);
}

static INPUT_SAMPLE M_Sample(const uint16_t keys)
{
    return (INPUT_SAMPLE) {
        .up = (keys & GAME_KEY_UP) != 0,
        .down = (keys & GAME_KEY_DOWN) != 0,
        .left = (keys & GAME_KEY_LEFT) != 0,
        .right = (keys & GAME_KEY_RIGHT) != 0,
        .ok = (keys & GAME_KEY_OK) != 0,
        .shot = (keys & GAME_KEY_SHOT) != 0,
        .cancel = (keys & GAME_KEY_CANCEL) != 0,
    };
}

// Runs one update of the top scene with keys, and again while the top
// scene changes to one this test runs, as the program drains. A failure
// shuts the program down, as quitting does.
static OPENING_EVENTS M_Update(const uint16_t keys)
{
    const INPUT_SAMPLE sample = M_Sample(keys);
    memset(&m_Events, 0, sizeof(m_Events));
    Input_Store(&sample);
    while (true) {
        const SCENE top = m_Stack[m_Depth - 1];
        const SCENE_STRATEGY *const strategy = M_Strategy(top);
        if (strategy == nullptr) {
            return m_Events;
        }
        strategy->update();
        if (m_Stack[m_Depth - 1] == top) {
            return m_Events;
        }
    }
}

static OPENING_EVENTS M_Tick(FIXTURE *const f, const uint16_t keys)
{
    Wait_VSync();
    return M_Update(keys);
}

// Begins the scene as the program's first, which runs no update.
static RESULT M_TryBegin(FIXTURE *const f)
{
    fake_Assets.opening = *f->assets;
    return g_SceneOpening.begin(SCENE_NONE);
}

static void M_Begin(FIXTURE *const f)
{
    CHECK(Result_Ignore(M_TryBegin(f)));
    CHECK_EQ_INT(m_ScoreBegins, 1);
}

static void M_Menu(FIXTURE *const f)
{
    M_Begin(f);
    M_Update(0);
    for (unsigned i = 0; i < 96; i++) {
        CHECK(!M_Tick(f, 0).quit);
    }
    CHECK_EQ_INT(m_Scans, 1);
    CHECK_EQ_INT(f->session->seed, 1);
}

// Idles on the menu until the frame that starts a demo, holding keys.
static void M_Idle(FIXTURE *const f, const uint16_t keys)
{
    M_Menu(f);
    for (unsigned i = 0; i < 639; i++) {
        CHECK(!M_Tick(f, keys).demo);
    }
    CHECK_EQ_INT(f->session->seed, 640);
    // OP's title roll ends one step short of full tone, and the menu keeps
    // it until a subscreen returns.
    CHECK_EQ_INT(g_Palette->tone, 99);
}

// Runs the demo's one-tone-step fade out and its handoff to MAIN.
static void M_FadeToDemo(FIXTURE *const f)
{
    unsigned ticks = 0;
    while (!M_Tick(f, GAME_KEY_SHOT).demo) {
        CHECK(++ticks < 128);
        CHECK_EQ_INT(f->session->seed, 640);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!M_Tick(f, 0).demo);
    CHECK_EQ_INT(f->session->seed, 640);
    CHECK_EQ_INT(m_AudioEnds, 0);
}

TEST(title_to_menu_keeps_the_ranking_palette_and_binds_the_gaiji)
{
    for (unsigned demo = 0; demo < 2; demo++) {
        FIXTURE f;
        M_Init(&f, true, true, demo);
        M_Menu(&f);
        CHECK_EQ_INT(m_AudioBegins, 1);
        CHECK_EQ_INT(m_Stops, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(m_MenuLoads, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(m_Starts, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(g_Palette->colors[1][0], 77);
        CHECK_EQ_INT(g_Text->attributes[0][0], TEXT_WHITE);
        Text_PutGaiji(0, 0, 1, TEXT_WHITE);
        uint8_t *const text = Mem_Alloc(VIDEO_VISIBLE_SIZE);
        Text_Scanout(text, VIDEO_WIDTH);
        CHECK_EQ_INT(text[0], 8);
        M_Switch(SCENE_NONE);
        Text_Scanout(text, VIDEO_WIDTH);
        CHECK_EQ_INT(text[0], 0);
        CHECK_EQ_INT(m_AudioEnds, 1);
        CHECK_EQ_INT(m_ScoreEnds, 1);
        Mem_Free(text);
        M_End(&f);
    }
}

TEST(menu_cancel_advances_the_seed_and_quits_after_one_frame)
{
    FIXTURE f;
    M_Init(&f, true, true, 0);
    M_Menu(&f);
    const uint32_t seed = f.session->seed;
    CHECK(!M_Update(GAME_KEY_CANCEL).quit);
    CHECK(!M_Update(GAME_KEY_CANCEL).quit);
    CHECK_EQ_INT(f.session->seed, seed);
    CHECK(!M_Tick(&f, 0).quit);
    CHECK_EQ_INT(f.session->seed, seed + 1);
    CHECK(!M_Tick(&f, GAME_KEY_CANCEL).quit);
    CHECK(M_Tick(&f, 0).quit);
    CHECK_EQ_INT(f.session->seed, seed + 2);
    M_End(&f);
}

TEST(setup_finishes_before_audio_and_logo_flag_waits_for_completion)
{
    FIXTURE f;
    M_Init(&f, false, false, 0);
    M_Begin(&f);
    CHECK_EQ_INT(m_AudioBegins, 0);
    for (unsigned edge = 1; edge <= 131; edge++) {
        const uint16_t keys = edge == 40 || edge == 90 ? GAME_KEY_OK : 0;
        M_Tick(&f, keys);
        if (edge < 131) {
            CHECK_EQ_INT(m_AudioBegins, 0);
            CHECK(!f.session->options.setup_complete);
        }
    }
    CHECK_EQ_INT(m_AudioBegins, 1);
    CHECK_EQ_INT(m_LogoLoads, 1);
    CHECK_EQ_INT(m_Stops, 0);
    CHECK_EQ_INT(f.session->options.difficulty, 1);
    CHECK_EQ_INT(g_Settings->difficulty, 1);
    CHECK_EQ_INT(g_Settings->music, 2);
    CHECK_EQ_INT(g_Settings->sound_effects, 1);
    CHECK(g_Settings->setup_complete);
    CHECK(!f.session->logo_shown);
    m_Measure = 2;
    M_Update(GAME_KEY_SHOT);
    CHECK(!f.session->logo_shown);
    for (unsigned edge = 132; edge <= 231; edge++) {
        M_Tick(&f, GAME_KEY_SHOT);
        CHECK_EQ_INT(f.session->logo_shown, edge == 231);
    }
    CHECK_EQ_INT(m_Stops, 1);
    CHECK_EQ_INT(m_Scans, 0);
    for (unsigned edge = 232; edge <= 327; edge++) {
        M_Tick(&f, 0);
    }
    CHECK_EQ_INT(m_Scans, 1);
    CHECK_EQ_INT(m_MenuLoads, 1);
    CHECK_EQ_INT(f.session->seed, 1);
    M_End(&f);
}

TEST(failed_begin_remains_closed_until_end)
{
    FIXTURE f;
    M_Init(&f, true, true, 0);
    m_FailAudio = true;
    CHECK(!Result_Ignore(M_TryBegin(&f)));
    CHECK(M_Update(0).quit);
    CHECK_EQ_INT(m_Scans, 0);
    M_End(&f);
    CHECK_EQ_INT(m_AudioEnds, 0);
    CHECK_EQ_INT(m_ScoreEnds, 1);
}

TEST(return_from_maine_ends_its_processes)
{
    static const SCENE scenes[] = { SCENE_NAME_ENTRY, SCENE_VERDICT };
    for (size_t i = 0; i < ARRAY_SIZE(scenes); i++) {
        FIXTURE f;
        M_Init(&f, true, true, 0);
        fake_Assets.opening = *f.assets;
        CHECK(Result_Ignore(g_SceneOpening.begin(scenes[i])));
        CHECK_EQ_INT(m_AudioEnds, 1);
        CHECK_EQ_INT(m_ScoreEnds, 1);
        CHECK_EQ_INT(m_ScoreBegins, 1);
        M_End(&f);
    }
}

TEST(begin_starts_the_display_unscrolled_on_page_0)
{
    FIXTURE f;
    M_Init(&f, true, true, 0);
    fake_Assets.opening = *f.assets;
    Video_ScrollUp(214);
    Video_AccessPage(1);
    Video_ShowPage(1);
    CHECK(Result_Ignore(g_SceneOpening.begin(SCENE_GAMEPLAY)));
    CHECK_EQ_INT(g_Video->scroll, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_End(&f);
}

TEST(idle_demo_preempts_quit_without_incrementing_seed)
{
    for (size_t at = 0; at < 5; at++) {
        FIXTURE f;
        M_Init(&f, true, true, 0);
        f.session->demo = (uint8_t)at;
        M_Idle(&f, 0);
        m_Fade = 0;
        const OPENING_EVENTS events = M_Tick(&f, GAME_KEY_CANCEL);
        CHECK(!events.quit && !events.demo);
        CHECK_EQ_INT(f.session->demo, at % 4 + 1);
        CHECK(f.session->demo_prepared);
        CHECK_EQ_INT(f.session->seed, 640);
        CHECK_EQ_INT(g_Palette->tone, 100);
        M_FadeToDemo(&f);
        CHECK_EQ_INT(m_Fade, 0);
        Session_BeginDemo();
        M_End(&f);
    }
}

TEST(left_and_right_count_as_idle_and_ask_for_the_extra_demo)
{
    for (unsigned unlocked = 0; unlocked < 2; unlocked++) {
        FIXTURE f;
        M_Init(&f, true, true, 0);
        f.session->demo = 2;
        for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
             character++) {
            m_Scores.extra_playable[character] =
                unlocked != 0 || character != CHARACTER_MIMA;
        }
        const uint16_t keys = GAME_KEY_LEFT | GAME_KEY_RIGHT;
        M_Idle(&f, keys);
        m_Fade = 0;
        const int16_t tone = g_Palette->tone;
        CHECK(!M_Tick(&f, keys).demo);
        if (unlocked != 0) {
            CHECK_EQ_INT(f.session->demo, SESSION_DEMO_COUNT);
            CHECK_EQ_INT(f.session->demo_stage, STAGE_EXTRA);
            CHECK_EQ_INT(m_Fade, 8);
            M_FadeToDemo(&f);
            Session_BeginDemo();
        } else {
            CHECK_EQ_INT(f.session->demo, 0);
            CHECK(!f.session->demo_prepared);
            CHECK_EQ_INT(f.session->seed, 641);
            CHECK_EQ_INT(g_Palette->tone, tone);
            for (unsigned i = 0; i < 640; i++) {
                CHECK(!M_Tick(&f, 0).demo);
            }
            CHECK_EQ_INT(f.session->demo, 1);
            CHECK(f.session->demo_prepared);
            Session_BeginDemo();
        }
        M_End(&f);
    }
}
