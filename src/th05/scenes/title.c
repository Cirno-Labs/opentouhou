#include "th05/scenes/title.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/main_menu.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"

#include <string.h>

#define M_ROLL_FRAMES 64
#define M_ROLL_FRAMES_PER_CEL 8
#define M_SETTLE_FRAMES 16
#define M_FADE_FRAMES 16
#define M_FADE_FRAMES_PER_CEL 4
// Frames without input on the main menu before a demo starts.
#define M_IDLE_FRAMES 640
// Left and Right alone ask for the hidden Extra demo.
#define M_EXTRA_DEMO_KEYS (GAME_KEY_LEFT | GAME_KEY_RIGHT)

typedef enum {
    TITLE_ROLL,
    TITLE_SETTLE,
    TITLE_FADE,
    TITLE_MENU,
    TITLE_WAIT,
    TITLE_FOREIGN,
    TITLE_DEMO_FADE,
    TITLE_DEMO_HANDOFF,
    TITLE_EXIT,
    TITLE_FAILED,
} TITLE_PHASE;

static const CLIP m_Screen = {
    .left = 0,
    .top = 0,
    .right = VIDEO_WIDTH - 1,
    .bottom = VIDEO_HEIGHT - 1,
};

static struct {
    const TITLE_ASSETS *assets;
    WAIT wait;
    FADE demo_fade;
    TITLE_PHASE phase;
    SCENE foreign;
    uint8_t frame;
    uint8_t access;
    uint8_t show;
    int16_t idle;
    bool demo;
    bool quit;
} m_Title;

static void M_Flip(void)
{
    Video_AccessPage(m_Title.access);
    Video_ShowPage(m_Title.show);
    m_Title.access = m_Title.show;
    m_Title.show = (uint8_t)(1 - m_Title.show);
}

// Puts each cel on the two pages in turn, with its palette.
static void M_Roll(void)
{
    if (m_Title.frame % M_ROLL_FRAMES_PER_CEL <= 1) {
        const PI_IMAGE *const cel =
            &m_Title.assets->slides[m_Title.frame / M_ROLL_FRAMES_PER_CEL];
        Palette_Import(cel->palette);
        Palette_Show();
        Draw_Picture(cel, 0, 278);
    }
    Wait_Delay(&m_Title.wait, 1);
}

static void M_Fade(void)
{
    if (m_Title.frame % M_FADE_FRAMES_PER_CEL <= 1) {
        const uint8_t cel = m_Title.frame / M_FADE_FRAMES_PER_CEL;
        Draw_MaskedPicture(&m_Title.assets->background, 0, 0, cel);
    }
    Wait_Delay(&m_Title.wait, 1);
}

static void M_Settle(void)
{
    Video_CopyPage(1);
    if (!m_Title.demo) {
        Audio_LoadSong(MUSIC_OP);
        Audio_StartSong();
    }
    Video_AccessPage(0);
    Video_ShowPage(0);
    Wait_Delay(&m_Title.wait, M_SETTLE_FRAMES);
    m_Title.phase = TITLE_SETTLE;
}

static void M_Finish(void)
{
    const PI_IMAGE *const background = &m_Title.assets->background;
    Video_AccessPage(1);
    Video_ShowPage(0);
    Palette_Import(background->palette);
    Palette_Show();
    Draw_Picture(background, 0, 0);
    Video_CopyPage(0);
}

static void M_ActivateBank(const BFNT *const bank)
{
    if (bank->has_palette) {
        Palette_Import(bank->palette);
    }
}

// Reads the clear flags and enters the ranking banks, whose palettes
// replace the raw palette without showing it, as OP does before its menu.
static void M_OpenMenu(void)
{
    const OPENING_ASSETS *const assets = &g_Assets->opening;
    HighScores_ReadClearData();
    M_ActivateBank(&assets->score_numerals);
    M_ActivateBank(&assets->score_labels);
    MainMenu_Begin(
        &assets->menu, &assets->title.background, g_HighScores->extra_unlocked);
    m_Title.phase = TITLE_MENU;
}

// Returns whether the reveal is complete.
static bool M_Reveal(void)
{
    while (m_Title.phase != TITLE_MENU && Wait_Ready(&m_Title.wait)) {
        switch (m_Title.phase) {
        case TITLE_ROLL:
            M_Flip();
            Palette_SetTone(100 - M_ROLL_FRAMES + m_Title.frame);
            if (++m_Title.frame < M_ROLL_FRAMES) {
                M_Roll();
            } else {
                M_Settle();
            }
            break;
        case TITLE_SETTLE:
            m_Title.frame = 0;
            m_Title.phase = TITLE_FADE;
            M_Fade();
            break;
        case TITLE_FADE:
            M_Flip();
            if (++m_Title.frame < M_FADE_FRAMES) {
                M_Fade();
            } else {
                M_Finish();
                M_OpenMenu();
            }
            break;
        default:
            ASSERT(false);
        }
    }
    return m_Title.phase == TITLE_MENU;
}

// Returns whether every character can play the Extra Stage, having
// cleared a rank below it without a Continue, which the hidden Extra
// demo needs.
static bool M_ExtraDemoUnlocked(void)
{
    for (CHARACTER character = CHARACTER_REIMU; character < CHARACTER_COUNT;
         character++) {
        if (!g_HighScores->extra_playable[character]) {
            return false;
        }
    }
    return true;
}

// Starts the next demo after the idle frames, or ends the rotation when
// the hidden Extra demo is asked for before it is unlocked. Returns
// whether a demo starts.
static bool M_StartDemo(void)
{
    const bool extra = g_Input->actions == M_EXTRA_DEMO_KEYS;
    if (extra && !M_ExtraDemoUnlocked()) {
        Session_StopDemos();
        m_Title.idle = 0;
        return false;
    }
    Session_PrepareDemo(extra);
    if (extra) {
        Audio_FadeSong(8);
    }
    Fade_Begin(&m_Title.demo_fade, PALETTE_FADE_TO_BLACK, 1);
    m_Title.phase = TITLE_DEMO_FADE;
    return true;
}

static RESULT M_Menu(void)
{
    MAIN_MENU_EVENTS events;
    const RESULT result = MainMenu_Update(g_Input->actions, &events);
    Settings_Set(&g_Session->options);
    MUST(result);
    if (events.action == MAIN_MENU_GAME || events.action == MAIN_MENU_EXTRA) {
        Session_PrepareSelection(events.action == MAIN_MENU_EXTRA);
        m_Title.foreign = SCENE_SELECT;
        m_Title.phase = TITLE_FOREIGN;
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        return OK;
    }
    if (events.action == MAIN_MENU_MUSIC) {
        m_Title.foreign = SCENE_MUSIC_ROOM;
        m_Title.phase = TITLE_FOREIGN;
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        return OK;
    }
    if (events.action == MAIN_MENU_SCORES) {
        m_Title.foreign = SCENE_HIGH_SCORES;
        m_Title.phase = TITLE_FOREIGN;
        Scene_Notify(SCENE_EVENT_OPEN_HIGH_SCORES);
        return OK;
    }
    if (events.main_iteration && m_Title.idle >= M_IDLE_FRAMES
        && M_StartDemo()) {
        return OK;
    }
    // Holding the hidden demo's keys still counts as idle.
    const uint16_t actions = g_Input->actions;
    const bool idle = actions == 0 || actions == M_EXTRA_DEMO_KEYS;
    m_Title.idle = idle ? Math16_Wrap((int32_t)m_Title.idle + 1) : 0;
    Session_AdvanceMenuSeed();
    m_Title.quit = events.quit;
    Wait_Delay(&m_Title.wait, 1);
    m_Title.phase = TITLE_WAIT;
    return OK;
}

// Drains ready work at the last serviced sound/VSync time and samples only
// at the original input requests. Holds while the selection is pushed over
// it, and resumes the menu on the shared latch the selection left, without
// another reset or sample.
static RESULT M_Run(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Title.phase) {
        case TITLE_ROLL:
        case TITLE_SETTLE:
        case TITLE_FADE:
            if (!M_Reveal()) {
                return OK;
            }
            break;
        case TITLE_MENU:
            Input_KeepSample(sample);
            return M_Menu();
        case TITLE_WAIT:
            if (!Wait_Ready(&m_Title.wait)) {
                return OK;
            }
            m_Title.phase = m_Title.quit ? TITLE_EXIT : TITLE_MENU;
            break;
        case TITLE_FOREIGN:
            if (Scene_IsOpen(m_Title.foreign)) {
                return OK;
            }
            MainMenu_Return(g_Input->actions);
            return M_Menu();
        case TITLE_DEMO_FADE:
            if (Fade_Update(&m_Title.demo_fade)) {
                m_Title.phase = TITLE_DEMO_HANDOFF;
                Scene_Notify(SCENE_EVENT_START);
            }
            return OK;
        case TITLE_DEMO_HANDOFF:
            return OK;
        case TITLE_EXIT:
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return OK;
        case TITLE_FAILED:
            ASSERT(false);
        }
    }
}

static void M_Update(void)
{
    ASSERT(m_Title.assets != nullptr);
    if (m_Title.phase == TITLE_FAILED
        || !Result_Log(M_Run(g_InputSample), LOG_LEVEL_ERROR)) {
        m_Title.phase = TITLE_FAILED;
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const TITLE_ASSETS *const assets = &g_Assets->opening.title;
    const bool demo = g_Session->demo != 0;
    ASSERT(m_Title.assets == nullptr);
    memset(&m_Title, 0, sizeof(m_Title));
    m_Title.assets = assets;
    m_Title.demo = demo;
    if (!demo) {
        Audio_StopSong();
    }
    Palette_SetTone(0);
    Video_AccessPage(0);
    Video_ShowPage(0);
    Video_AccessPage(1);
    Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 1);
    Video_AccessPage(0);
    Draw_BoxFill(&m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, 1);
    Video_CopyPage(1);
    m_Title.access = 1;
    m_Title.show = 0;
    Video_AccessPage(0);
    Video_ShowPage(0);
    M_Roll();
    return OK;
}

static void M_End(const SCENE next)
{
    MainMenu_End();
    memset(&m_Title, 0, sizeof(m_Title));
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
