#include "th02/scenes/title.h"

#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/session.h"
#include "th02/settings.h"
#include "th02/wait.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/utils.h"
#include "pc98/zun/logo1.h"

#include <string.h>

typedef enum {
    TITLE_READY,
    TITLE_WAIT_FRAMES,
    TITLE_WAIT_VSYNC,
    TITLE_COMPLETE,
} TITLE_WAIT;

typedef struct {
    TITLE_WAIT wait;
    uint16_t count;
    uint8_t demo_num;
} TITLE_EVENTS;

typedef struct {
    SOUND_EFFECT force_effect;
    bool complete;
} TITLE_FLASH_EVENTS;

typedef struct {
    const PICTURE_VIEW *images;
    uint8_t frame;
} TITLE_FLASH;

typedef enum {
    TITLE_PREPARE,
    TITLE_MENU_BACKGROUND,
    TITLE_BACKGROUND,
    TITLE_DOOR,
    TITLE_HOLD,
    TITLE_FLASHING,
    TITLE_CREDITS,
    TITLE_FADE_BEGIN,
    TITLE_FADE,
    TITLE_DONE,
} TITLE_PHASE;

typedef struct {
    const TITLE_ASSETS *assets;
    uint8_t demo_num;
    PALETTE_FADE fade;
    TITLE_PHASE phase;
    uint8_t door_step;
} TITLE_SCREEN;

static TITLE_SCREEN m_Screen;
static TITLE_FLASH m_Flash;

static const char m_Zun[] = "ZUN";

static void M_ScreenImage(const PICTURE *const image, const uint8_t page)
{
    Video_AccessPage(page);
    Palette_Import(image->palette);
    Palette_Show();
    Video_PutImage8(
        g_DrawClip, image->view.pixels, image->view.width, image->view.height,
        0, 0);
}

static void M_Door(void)
{
    const uint8_t step = m_Screen.door_step++;
    if (step < 40) {
        const TEXT_CHARACTER space = { .code = ' ' };
        for (uint16_t y = 0; y < TRAM_ROWS; y++) {
            Text_PutCharacter(39 - step, y, &space, TRAM_WHITE);
            Text_PutCharacter(40 + step, y, &space, TRAM_WHITE);
        }
    }
    Palette_SetTone(200 - step * 2);
}

static void M_Credits(void)
{
    const GAIJI *const glyphs = m_Screen.assets->menu.glyphs;
    const TEXT_GAIJI zun = Text_ToGaiji(m_Zun);
    Palette_SetTone(200);
    Video_AccessPage(1);
    Draw_Gaiji(glyphs, 548, 384, 0xdf, 0, false);
    Draw_GaijiString(glyphs, 564, 384, 16, zun.glyphs, 0);
    Draw_Gaiji(glyphs, 544, 380, 0xdf, 6, false);
    Draw_GaijiString(glyphs, 560, 380, 16, zun.glyphs, 6);
    Video_CopyPage(0);
}

// Starts the 18-frame title flash, requesting the pillar effect first.
static TITLE_FLASH_EVENTS M_BeginFlash(
    const PICTURE_VIEW images[TITLE_FLASH_COUNT])
{
    memset(&m_Flash, 0, sizeof(m_Flash));

    m_Flash.images = images;
    return (TITLE_FLASH_EVENTS) { .force_effect = SOUND_EFFECT_PILLAR };
}

// Advances the flash one frame; completion restores page zero.
static TITLE_FLASH_EVENTS M_AdvanceFlash(void)
{
    TITLE_FLASH_EVENTS events = { .force_effect = SOUND_EFFECT_NONE };
    if (m_Flash.frame == 18) {
        Video_ShowPage(0);
        m_Flash.images = nullptr;
        events.complete = true;
        return events;
    }
    const uint8_t frame = m_Flash.frame++;
    Video_ShowPage(1 - frame % 2);
    if (frame == 0 || frame == 5 || frame == 10) {
        const PICTURE_VIEW *const image = &m_Flash.images[frame / 5];
        Video_PutImage8(
            g_DrawClip, image->pixels, image->width, image->height, 0, 0);
    }
    if (frame % 3 < 2) {
        Palette_SetTone(frame % 3 == 0 ? 150 : 100);
    }
    return events;
}

static void M_ScreenInit(void)
{
    memset(&m_Screen, 0, sizeof(m_Screen));
    memset(&m_Flash, 0, sizeof(m_Flash));
}

static void M_ScreenBegin(
    const TITLE_ASSETS *const assets, const uint8_t demo_num)
{
    M_ScreenInit();
    m_Screen.assets = assets;
    m_Screen.demo_num = demo_num;
}

static TITLE_EVENTS M_ScreenUpdate(void)
{
    TITLE_EVENTS events = { .demo_num = m_Screen.demo_num };
    if (m_Screen.phase == TITLE_DONE) {
        events.wait = TITLE_COMPLETE;
        return events;
    }
    switch (m_Screen.phase) {
    case TITLE_PREPARE:
        Text_Fill(' ', TRAM_BLACK | TRAM_REVERSE);
        m_Screen.phase = TITLE_MENU_BACKGROUND;
        break;
    case TITLE_MENU_BACKGROUND:
        M_ScreenImage(&m_Screen.assets->menu.background, 1);
        m_Screen.phase = TITLE_BACKGROUND;
        break;
    case TITLE_BACKGROUND:
        M_ScreenImage(&m_Screen.assets->background, 0);
        m_Screen.phase = TITLE_DOOR;
        Palette_SetTone(200);
        break;
    case TITLE_DOOR:
        if (m_Screen.door_step < 50) {
            M_Door();
            events.wait = TITLE_WAIT_FRAMES;
            events.count = 1;
            break;
        }
        Palette_SetTone(100);
        if (m_Screen.demo_num == 0) {
            Audio_LoadSong(MUSIC_OP);
        }
        events.wait = TITLE_WAIT_FRAMES;
        events.count = 18;
        m_Screen.phase = TITLE_HOLD;
        break;
    case TITLE_HOLD: {
        const TITLE_FLASH_EVENTS flash_events =
            M_BeginFlash(m_Screen.assets->flash);
        Audio_ForceEffect(flash_events.force_effect);
        m_Screen.phase = TITLE_FLASHING;
        break;
    }
    case TITLE_FLASHING: {
        const TITLE_FLASH_EVENTS flash_events = M_AdvanceFlash();
        if (flash_events.complete) {
            m_Screen.phase = TITLE_CREDITS;
        } else {
            events.wait = TITLE_WAIT_FRAMES;
            events.count = 1;
        }
        break;
    }
    case TITLE_CREDITS:
        M_Credits();
        if (m_Screen.demo_num == 0) {
            Audio_StartSong();
        }
        m_Screen.demo_num = 0;
        m_Screen.phase = TITLE_FADE_BEGIN;
        break;
    case TITLE_FADE_BEGIN:
        Palette_Import(m_Screen.assets->menu.palette);
        Palette_Show();
        Palette_BeginFade(&m_Screen.fade, PALETTE_WHITE_IN, 6);
        events.wait = TITLE_WAIT_VSYNC;
        events.count = 1;
        m_Screen.phase = TITLE_FADE;
        break;
    case TITLE_FADE:
        if (Palette_FadeVSync(&m_Screen.fade)) {
            events.wait = TITLE_COMPLETE;
            m_Screen.phase = TITLE_DONE;
        } else {
            events.wait = TITLE_WAIT_VSYNC;
            events.count = 1;
        }
        break;
    case TITLE_DONE:
        events.wait = TITLE_COMPLETE;
        break;
    }
    events.demo_num = m_Screen.demo_num;
    return events;
}

static const char *const m_TitleFlashImages[] = {
    "opa.pi",
    "opb.pi",
    "opc.pi",
};

static RESULT M_LoadScreen(
    VFS *const files, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(
        files, "op2.pi", allocator, &assets->menu.background));
    MUST(Pictures_LoadPicture(files, "op.pi", allocator, &assets->background));
    for (size_t i = 0; i < ARRAY_SIZE(m_TitleFlashImages); i++) {
        PICTURE image;
        MUST(Pictures_LoadPicture(
            files, m_TitleFlashImages[i], allocator, &image));
        assets->flash[i] = image.view;
    }

    uint8_t colors[16][3];
    for (size_t i = 0; i < 16; i++) {
        const GFX_COLOR color = assets->background.palette[i];
        colors[i][0] = color.red;
        colors[i][1] = color.green;
        colors[i][2] = color.blue;
    }
    READER rgb;
    MUST(Vfs_Open(files, "op.rgb", VFS_STREAM, &rgb));
    const RESULT result = Pictures_ReadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(result);
    for (size_t i = 0; i < 16; i++) {
        assets->menu.palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    return OK;
}

typedef struct {
    TITLE_MENU_ACTION action;
    uint16_t score_frames;
    uint8_t demo;
    bool wait_frame;
    bool quit;
} TITLE_MENU_EVENTS;

typedef struct {
    MENU_NAV nav;
    SESSION *session;
    SETTINGS *settings;
    const TITLE_ASSETS *assets;
    const OPTIONS_TEXT *option_text;
    TRAM_CONSOLE *console;
    uint8_t clear_attribute;
    uint16_t idle_frame;
    OPTIONS_SAMPLE options;
    uint8_t demo;
    bool initialized;
    bool input_allowed;
    bool quit;
    bool suspended;
    TITLE_MENU_ACTION pending;
} TITLE_MENU;

static TITLE_MENU m_Menu;
static OPTIONS_CONTEXT m_OptionsContext;

static const char m_Rank[] = "RANK";
static const char *const m_Items[] = {
    "START", "EXTRA START", "HISCORE", "OPTION", "MUSIC MODE", "QUIT",
};

static void M_MenuInitRender(
    const TITLE_ASSETS *const assets, const SETTINGS *const settings,
    TRAM_CONSOLE *const console, const uint8_t clear_attribute)
{
    Menu_Clear(console, clear_attribute);
    Video_ShowPage(1);
    Draw_ChargerDisable();
    Video_CopyPage(0);
    for (size_t i = 0; i < 6; i++) {
        const int16_t length = (int16_t)strlen(m_Items[i]);
        Draw_GaijiString(
            assets->menu.glyphs, 324 - length * 8, 260 + i * 16, 16,
            Text_ToGaiji(m_Items[i]).glyphs, 0);
    }
    Draw_GaijiString(
        assets->menu.glyphs, 212, 372, 16, Text_ToGaiji(m_Rank).glyphs, 0);
    Draw_GaijiString(
        assets->menu.glyphs, 308, 372, 16,
        Text_ToGaiji(Menu_GetDifficultyName(settings->difficulty)).glyphs, 0);
    Video_ShowPage(0);
}

static void M_MenuPutRender(
    const SETTINGS *const settings, const bool extra_unlocked,
    const int8_t selection, const uint16_t attribute)
{
    if (selection >= 0 && selection < 6) {
        const uint16_t color =
            selection == 1 && !extra_unlocked ? TRAM_BLUE : attribute;
        Text_PutGaijiString(
            (uint16_t)(40 - strlen(m_Items[selection])), 16 + selection,
            Text_ToGaiji(m_Items[selection]).glyphs, color);
    }
    Text_PutGaijiString(26, 23, Text_ToGaiji(m_Rank).glyphs, TRAM_GREEN);
    Text_PutGaijiString(
        38, 23,
        Text_ToGaiji(Menu_GetDifficultyName(settings->difficulty)).glyphs,
        TRAM_GREEN);
}

static void M_MenuRestore(const TITLE_ASSETS *const assets)
{
    const PICTURE *const background = &assets->menu.background;
    ASSERT(g_DrawGrcg->mode == 0);
    Video_AccessPage(1);
    Video_ShowPage(0);
    Palette_Import(background->palette);
    Palette_Show();
    Video_PutImage8(
        g_DrawClip, background->view.pixels, background->view.width,
        background->view.height, 0, 0);
    Palette_Import(assets->menu.palette);
    Palette_Show();
    Draw_ChargerDisable();
    Video_CopyPage(0);
    Video_AccessPage(0);
}

static void M_MenuPut(const int8_t selection, const uint16_t attribute)
{
    if (m_Menu.assets != nullptr) {
        M_MenuPutRender(
            m_Menu.settings, m_Menu.nav.extra_unlocked, selection, attribute);
    }
}

static TITLE_MENU_EVENTS M_MenuSuspend(const TITLE_MENU_ACTION action)
{
    m_Menu.suspended = true;
    m_Menu.pending = action;
    return (TITLE_MENU_EVENTS) {
        .action = action,
        .score_frames = action == TITLE_MENU_SCORES ? 2000 : 0,
        .demo = action == TITLE_MENU_DEMO ? m_Menu.demo : 0,
        .quit = m_Menu.quit,
    };
}

static TITLE_MENU_EVENTS M_MenuFinish(TITLE_MENU_EVENTS events)
{
    m_Menu.session->frame = (int32_t)((uint32_t)m_Menu.session->frame + 1u);
    m_Menu.idle_frame = (uint16_t)(m_Menu.idle_frame + 1u);
    events.wait_frame = true;
    events.quit = m_Menu.quit;
    return events;
}

static TITLE_MENU_EVENTS M_MenuTail(
    const uint16_t keys, const bool allowed, const TITLE_MENU_EVENTS events)
{
    if (allowed) {
        if ((keys & GAME_KEY_CANCEL) != 0) {
            m_Menu.quit = true;
        }
        if (keys != 0) {
            m_Menu.input_allowed = false;
            m_Menu.idle_frame = 0;
        }
    }
    if (m_Menu.idle_frame > 640) {
        return M_MenuSuspend(TITLE_MENU_DEMO);
    }
    return M_MenuFinish(events);
}

static TITLE_MENU_SAMPLE M_MenuGetSample(void)
{
    return (TITLE_MENU_SAMPLE) {
        .selection = m_Menu.nav.selection,
        .idle_frame = m_Menu.idle_frame,
        .in_options = m_Menu.nav.in_option,
        .main_ready = m_Menu.initialized,
        .main_input = m_Menu.input_allowed,
        .options_ready = m_Menu.options.ready,
        .options_input = m_Menu.options.input,
    };
}

static void M_MenuInit(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    Options_Init();
}

static void M_MenuBegin(
    SESSION *const session, SETTINGS *const settings,
    const TITLE_ASSETS *const assets, const OPTIONS_TEXT *const option_text,
    TRAM_CONSOLE *const console, const bool extra_unlocked, const uint8_t demo)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    m_Menu.session = session;
    m_Menu.settings = settings;
    m_Menu.assets = assets;
    m_Menu.option_text = option_text;
    m_Menu.console = console;
    m_Menu.clear_attribute =
        console != nullptr ? console->attribute : TRAM_WHITE;
    m_Menu.nav.extra_unlocked = extra_unlocked;
    m_Menu.demo = demo;
    memset(&m_OptionsContext, 0, sizeof(m_OptionsContext));
    m_OptionsContext.session = m_Menu.session;
    m_OptionsContext.settings = m_Menu.settings;
    m_OptionsContext.assets = &m_Menu.assets->menu;
    m_OptionsContext.text = m_Menu.option_text;
    m_OptionsContext.console = m_Menu.console;
    m_OptionsContext.clear_attribute = m_Menu.clear_attribute;
    m_OptionsContext.nav = &m_Menu.nav;
    m_OptionsContext.idle_frame = &m_Menu.idle_frame;
    Options_Begin(&m_OptionsContext);
}

static TITLE_MENU_EVENTS M_MenuUpdate(const uint16_t keys)
{
    TITLE_MENU_EVENTS events = { .quit = m_Menu.quit };
    if (m_Menu.nav.in_option) {
        const OPTIONS_EVENTS options_events = Options_Update(keys);
        m_Menu.options = options_events.sample;
        return (TITLE_MENU_EVENTS) { .wait_frame = options_events.wait_frame };
    }
    if (m_Menu.suspended) {
        return events;
    }
    if (!m_Menu.initialized) {
        m_Menu.input_allowed = false;
        m_Menu.initialized = true;
        if (m_Menu.assets != nullptr) {
            M_MenuInitRender(
                m_Menu.assets, m_Menu.settings, m_Menu.console,
                m_Menu.clear_attribute);
        }
        m_Menu.idle_frame = 0;
        for (int8_t i = 0; i < 6; i++) {
            M_MenuPut(i, m_Menu.nav.selection == i ? TRAM_WHITE : TRAM_YELLOW);
        }
    }
    if (keys == 0) {
        m_Menu.input_allowed = true;
    }
    if (m_Menu.input_allowed) {
        if ((keys & GAME_KEY_UP) != 0) {
            M_MenuPut(m_Menu.nav.selection, TRAM_YELLOW);
            Menu_Move(&m_Menu.nav, 5, -1);
            M_MenuPut(m_Menu.nav.selection, TRAM_WHITE);
        }
        if ((keys & GAME_KEY_DOWN) != 0) {
            M_MenuPut(m_Menu.nav.selection, TRAM_YELLOW);
            Menu_Move(&m_Menu.nav, 5, 1);
            M_MenuPut(m_Menu.nav.selection, TRAM_WHITE);
        }
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            switch (m_Menu.nav.selection) {
            case 0:
                return M_MenuSuspend(TITLE_MENU_START);
            case 1:
                return M_MenuSuspend(TITLE_MENU_EXTRA);
            case 2:
                if (m_Menu.assets != nullptr) {
                    Menu_Clear(m_Menu.console, m_Menu.clear_attribute);
                }
                return M_MenuSuspend(TITLE_MENU_SCORES);
            case 3:
                m_Menu.nav.selection = 0;
                m_Menu.nav.in_option = true;
                m_Menu.initialized = false;
                events.action = TITLE_MENU_OPTIONS;
                break;
            case 4:
                if (m_Menu.assets != nullptr) {
                    Menu_Clear(m_Menu.console, m_Menu.clear_attribute);
                }
                return M_MenuSuspend(TITLE_MENU_MUSIC);
            case 5:
                m_Menu.quit = true;
                break;
            }
        }
    }
    return M_MenuTail(keys, m_Menu.input_allowed, events);
}

static TITLE_MENU_EVENTS M_MenuResume(const uint16_t keys)
{
    TITLE_MENU_EVENTS events = { .quit = m_Menu.quit };
    if (!m_Menu.suspended) {
        return events;
    }
    const TITLE_MENU_ACTION pending = m_Menu.pending;
    m_Menu.suspended = false;
    m_Menu.pending = TITLE_MENU_NONE;
    if (pending == TITLE_MENU_SCORES) {
        if (m_Menu.assets != nullptr) {
            M_MenuRestore(m_Menu.assets);
        }
        m_Menu.initialized = false;
    } else if (pending == TITLE_MENU_MUSIC) {
        m_Menu.initialized = false;
    } else if (pending == TITLE_MENU_DEMO) {
        return M_MenuFinish(events);
    }
    return M_MenuTail(keys, true, events);
}

typedef enum {
    M_PHASE_LOGO,
    M_PHASE_TITLE,
    M_PHASE_MENU,
    M_PHASE_SUSPENDED,
    M_PHASE_DONE,
    M_PHASE_SCORES,
    M_PHASE_MUSIC,
    M_PHASE_START,
    M_PHASE_SHOT_FADE_IN,
    M_PHASE_SHOTS,
    M_PHASE_SHOT_FADE_OUT,
    M_PHASE_RETURN_SCORES,
} M_PHASE;

typedef struct {
    ZUN_LOGO1 logo;
    WAIT wait;
    M_PHASE phase;
    uint8_t logo_wait;
    bool quit_pending;
} M_PROGRAM;

typedef struct {
    const TITLE_ASSETS *assets;
    SESSION *session;
    SETTINGS *settings;
    TRAM_CONSOLE *console;
    const BFNT *logo;
    const SHOT_SELECT_ASSETS *shots;
    const HIGH_SCORES *scores;
    uint8_t next_demo;
    uint8_t last_demo;
    uint8_t clear_attribute;
    HIGH_SCORE_CLEARS clears;
    M_PROGRAM program;
} M_OPENING;

static M_OPENING m_Opening;

static bool M_WaitReady(void)
{
    if (!Wait_Ready(&m_Opening.program.wait, nullptr, 0)) {
        return false;
    }
    Wait_Cancel(&m_Opening.program.wait);
    return true;
}

static void M_Delay(const uint16_t frames)
{
    Wait_Delay(&m_Opening.program.wait, frames);
}

static bool M_RunScreen(void)
{
    while (true) {
        const TITLE_EVENTS events = M_ScreenUpdate();
        m_Opening.last_demo = events.demo_num;
        if (events.wait == TITLE_WAIT_FRAMES) {
            M_Delay(events.count);
            return false;
        }
        if (events.wait == TITLE_WAIT_VSYNC) {
            Wait_Edge(&m_Opening.program.wait);
            return false;
        }
        if (events.wait == TITLE_COMPLETE) {
            return true;
        }
    }
}

static TITLE_MENU_EVENTS M_Resume(uint16_t keys);

static TITLE_MENU_EVENTS M_Scores(const uint16_t keys)
{
    const SCORES_VIEW_EVENTS events = Scores_UpdateView(keys);
    if (events.done) {
        return M_Resume(0);
    }
    M_Delay(events.wait_frames);
    return (TITLE_MENU_EVENTS) {};
}

static TITLE_MENU_EVENTS M_ReturnScores(const uint16_t keys)
{
    const SCORES_VIEW_EVENTS events = Scores_UpdateView(keys);
    if (events.done) {
        Video_ShowPage(0);
        Video_AccessPage(0);
        m_Opening.program.phase = M_PHASE_TITLE;
        M_RunScreen();
    } else {
        M_Delay(events.wait_frames);
    }
    return (TITLE_MENU_EVENTS) {};
}

static TITLE_MENU_EVENTS M_Music(const uint16_t keys)
{
    const MUSIC_ROOM_EVENTS events = MusicRoom_Update(keys);
    if (events.done) {
        return M_Resume(0);
    }
    if (events.wait_frame) {
        M_Delay(1);
    }
    return (TITLE_MENU_EVENTS) {};
}

static void M_FadeWait(void)
{
    Wait_Edge(&m_Opening.program.wait);
}

static TITLE_MENU_EVENTS M_Shots(const uint16_t keys)
{
    while (true) {
        const SHOT_SELECT_EVENTS events = ShotSelect_Update(keys);
        if (events.wait == SHOT_SELECT_FRAME) {
            M_Delay(1);
            return (TITLE_MENU_EVENTS) {};
        }
        if (events.wait == SHOT_SELECT_FADE_OUT) {
            ShotSelect_BeginFadeOut();
            m_Opening.program.phase = M_PHASE_SHOT_FADE_OUT;
            M_FadeWait();
            return (TITLE_MENU_EVENTS) {};
        }
        if (events.wait == SHOT_SELECT_COMPLETE) {
            m_Opening.program.phase = M_PHASE_SUSPENDED;
            return (TITLE_MENU_EVENTS) { .action = m_Opening.session->stage
                                                 == STAGE_EXTRA
                                             ? TITLE_MENU_EXTRA
                                             : TITLE_MENU_START };
        }
    }
}

static TITLE_MENU_EVENTS M_ShotFade(const uint16_t keys)
{
    if (!ShotSelect_FadeVSync()) {
        M_FadeWait();
        return (TITLE_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == M_PHASE_SHOT_FADE_OUT) {
        return M_Shots(keys);
    }
    ShotSelect_BeginInput();
    m_Opening.program.phase = M_PHASE_SHOTS;
    return M_Shots(keys);
}

static TITLE_MENU_EVENTS M_MenuEvents(
    TITLE_MENU_EVENTS events, const uint16_t keys)
{
    if ((events.action == TITLE_MENU_START || events.action == TITLE_MENU_EXTRA)
        && m_Opening.shots != nullptr) {
        const SESSION_EVENTS start_events =
            Session_BeginStart(events.action == TITLE_MENU_EXTRA);
        Audio_ForceEffect(start_events.force_effect);
        m_Opening.program.phase = M_PHASE_START;
        M_Delay(start_events.wait_frames);
        return (TITLE_MENU_EVENTS) {};
    }
    if (events.action == TITLE_MENU_SCORES && m_Opening.scores != nullptr) {
        m_Opening.program.phase = M_PHASE_SCORES;
        Scores_BeginView(
            m_Opening.scores, m_Opening.settings, &m_Opening.assets->scores,
            events.score_frames);
        return M_Scores(keys);
    } else if (
        events.action == TITLE_MENU_MUSIC
        && m_Opening.assets->music.background.view.pixels != nullptr) {
        m_Opening.program.phase = M_PHASE_MUSIC;
        MusicRoom_Begin(&m_Opening.assets->music, &m_Opening.assets->menu);
        return M_Music(keys);
    } else if (events.action == TITLE_MENU_OPTIONS) {
        // M_MenuUpdate runs the options menu itself, so the program has
        // nothing to dispatch.
        events.action = TITLE_MENU_NONE;
    } else if (events.action != TITLE_MENU_NONE) {
        m_Opening.program.phase = M_PHASE_SUSPENDED;
    }
    if (events.wait_frame) {
        M_Delay(1);
    }
    if (events.quit) {
        m_Opening.program.quit_pending = true;
        if (events.wait_frame) {
            events.quit = false;
        } else {
            m_Opening.program.phase = M_PHASE_DONE;
        }
    }
    return events;
}

static TITLE_MENU_EVENTS M_Resume(const uint16_t keys)
{
    m_Opening.program.phase = M_PHASE_MENU;
    return M_MenuEvents(M_MenuResume(keys), keys);
}

static void M_LogoDraw(void)
{
    Video_TickLogo(&m_Opening.program.logo, m_Opening.logo->pixels);
    GFX_COLOR palette[16];
    ZunLogo1_Palette(&m_Opening.program.logo, m_Opening.logo->palette, palette);
    Video_SetPalette(palette);
    m_Opening.program.logo_wait = 2;
}

static void M_EnterTitle(void)
{
    if (m_Opening.last_demo == 0 && Audio_IsMusicOn()) {
        Audio_StopSong();
    }
    memset(&m_Opening.clears, 0, sizeof(m_Opening.clears));
    if (m_Opening.scores != nullptr) {
        Saves_GetClears(m_Opening.scores, &m_Opening.clears);
    }
    Wait_BeginProgram();
    Video_SetSplit(400, 0, 0);
    Video_ShowPage(0);
    Video_AccessPage(0);
    M_ScreenBegin(m_Opening.assets, m_Opening.last_demo);
    m_Opening.program.phase = M_PHASE_TITLE;
}

static TITLE_MENU_EVENTS M_Run(
    const bool reference_edge, const uint16_t keys, const bool skip_logo)
{
    if (m_Opening.program.phase == M_PHASE_DONE) {
        return (TITLE_MENU_EVENTS) { .quit = true };
    }
    if (m_Opening.program.phase == M_PHASE_SUSPENDED) {
        return (TITLE_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == M_PHASE_LOGO) {
        if (!reference_edge || --m_Opening.program.logo_wait != 0) {
            return (TITLE_MENU_EVENTS) {};
        }
        const bool running =
            Video_TickLogo(&m_Opening.program.logo, m_Opening.logo->pixels);
        if (running && !skip_logo) {
            M_LogoDraw();
            return (TITLE_MENU_EVENTS) {};
        }
        M_EnterTitle();
    }
    if (!M_WaitReady()) {
        return (TITLE_MENU_EVENTS) {};
    }
    if (m_Opening.program.quit_pending) {
        m_Opening.program.phase = M_PHASE_DONE;
        return (TITLE_MENU_EVENTS) { .quit = true };
    }
    if (m_Opening.program.phase == M_PHASE_SCORES) {
        return M_Scores(keys);
    }
    if (m_Opening.program.phase == M_PHASE_RETURN_SCORES) {
        return M_ReturnScores(keys);
    }
    if (m_Opening.program.phase == M_PHASE_MUSIC) {
        return M_Music(keys);
    }
    if (m_Opening.program.phase == M_PHASE_START) {
        Session_FinishStart(m_Opening.session, m_Opening.settings);
        g_Program.run.save_settings = true;
        if (m_Opening.console != nullptr) {
            Text_ConsoleClear(m_Opening.console);
        } else {
            Text_Fill(' ', m_Opening.clear_attribute);
        }
        ShotSelect_Begin(
            m_Opening.session, m_Opening.shots,
            m_Opening.session->stage == STAGE_EXTRA ? m_Opening.clears.extra
                                                    : m_Opening.clears.game);
        m_Opening.program.phase = M_PHASE_SHOT_FADE_IN;
        M_FadeWait();
        return (TITLE_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == M_PHASE_SHOT_FADE_IN
        || m_Opening.program.phase == M_PHASE_SHOT_FADE_OUT) {
        return M_ShotFade(keys);
    }
    if (m_Opening.program.phase == M_PHASE_SHOTS) {
        return M_Shots(keys);
    }
    if (m_Opening.program.phase == M_PHASE_TITLE) {
        if (!M_RunScreen()) {
            return (TITLE_MENU_EVENTS) {};
        }
        M_MenuBegin(
            m_Opening.session, m_Opening.settings, m_Opening.assets,
            m_Opening.assets->reduction, m_Opening.console,
            m_Opening.clears.extra_unlocked, m_Opening.next_demo);
        m_Opening.last_demo = 0;
        m_Opening.program.phase = M_PHASE_MENU;
    }
    return M_MenuEvents(M_MenuUpdate(keys), keys);
}

static RESULT M_LoadAll(
    VFS *const files, TEXT_FONT *const font, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    MUST(Sprites_LoadLogo(files, allocator, &assets->logo));
    MUST(Sprites_LoadGaiji(files, VFS_STREAM, &assets->gaiji));
    MUST(M_LoadScreen(files, allocator, assets));
    const FONTS_GLYPH_LOADER view = Fonts_GetGlyphLoader(font);
    MUST(Options_Load(&view, allocator, assets->reduction));
    MUST(Scores_LoadView(files, allocator, &assets->scores));
    MUST(MusicRoom_Load(files, &view, allocator, &assets->music));
    MUST(ShotSelect_Load(files, &view, allocator, &assets->shots));
    return OK;
}

TITLE_SAMPLE Title_GetSample(void)
{
    return (TITLE_SAMPLE) {
        .menu = M_MenuGetSample(),
        .logo_frame = m_Opening.program.logo.frame,
        .logo = m_Opening.program.phase == M_PHASE_LOGO,
        .in_menu = m_Opening.program.phase == M_PHASE_MENU,
    };
}

static void M_BeginLogo(
    const TITLE_ASSETS *const assets, SESSION *const session,
    SETTINGS *const settings, const HIGH_SCORES *const scores,
    TRAM_CONSOLE *const console, const uint8_t next_demo)
{
    memset(&m_Opening, 0, sizeof(m_Opening));
    M_ScreenInit();
    Session_CancelStart();
    M_MenuInit();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Init();
    m_Opening.assets = assets;
    m_Opening.session = session;
    m_Opening.settings = settings;
    m_Opening.console = console;
    m_Opening.logo = &assets->logo;
    m_Opening.shots = assets->shots.background.view.pixels != nullptr
        ? &assets->shots
        : nullptr;
    m_Opening.clear_attribute = console != nullptr ? console->attribute : 0xe1;
    m_Opening.next_demo = next_demo;
    m_Opening.scores = scores;
    Video_BeginLogo(&m_Opening.program.logo);
    M_LogoDraw();
}

static void M_BeginProgram(void)
{
    memset(&m_Opening.program, 0, sizeof(m_Opening.program));
    Session_CancelStart();
    M_MenuInit();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Reset();
    m_Opening.next_demo = (uint8_t)(m_Opening.session->demo_num % 3 + 1);
    M_EnterTitle();
}

static void M_BeginDemoReturn(const uint16_t keys)
{
    M_BeginProgram();
    if (m_Opening.scores != nullptr) {
        Palette_SetTone(100);
        Scores_BeginView(
            m_Opening.scores, m_Opening.settings, &m_Opening.assets->scores,
            350);
        m_Opening.program.phase = M_PHASE_RETURN_SCORES;
        M_ReturnScores(keys);
    }
}

void Title_Init(void)
{
    memset(&m_Opening, 0, sizeof(m_Opening));
    M_ScreenInit();
    Session_CancelStart();
    M_MenuInit();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Init();
}

RESULT Title_Load(
    VFS *const files, TEXT_FONT *const font, const ALLOCATOR *const allocator,
    TITLE_ASSETS *const assets)
{
    memset(assets, 0, sizeof(*assets));
    TITLE_ASSETS staged;
    memset(&staged, 0, sizeof(staged));
    MUST(M_LoadAll(files, font, allocator, &staged));
    *assets = staged;
    assets->menu.glyphs = &assets->gaiji;
    return OK;
}

// Holds the reference VSyncs counted by the last update, which tell
// whether this tick has one.
static uint64_t m_Edges;

// Starts the demo or the game that the menu chose, then MAIN or MAINE.
static void M_Start(const TITLE_MENU_EVENTS *const events)
{
    SESSION *const session = &g_Program.run.session;
    const bool demo = events->action == TITLE_MENU_DEMO;
    if (demo) {
        Session_BeginDemo(session, &g_Settings, events->demo);
        Session_ConfigureDemo(session);
        g_Program.run.save_settings = true;
        m_Opening.last_demo = events->demo;
    } else {
        Audio_FadeSong(15);
        Hook_Call(PROGRAM_EVENT_START, session);
    }
    Scene_Request(
        session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_GAMEPLAY);
}

static RESULT M_Begin(const SCENE from)
{
    m_Edges = g_WaitVSync->edges;
    g_Program.run.ending_program = false;
    if (from == SCENE_NONE) {
        M_BeginLogo(
            &g_Program.assets.title, &g_Program.run.session, &g_Settings,
            &g_Program.run.scores, &g_Program.display.console, 1);
        return OK;
    }
    Palette_SetTone(0);
    Text_ConsoleClear(&g_Program.display.console);
    Draw_ClipReset();
    g_Program.display.gaiji = g_Program.assets.title.gaiji;
    if (g_Program.run.session.demo_num != 0) {
        M_BeginDemoReturn(Input_Sense(g_Input));
    } else {
        M_BeginProgram();
        M_Run(false, Input_Sense(g_Input), Input_HasLogoKey(g_Input));
    }
    return OK;
}

static void M_Update(void)
{
    const bool edge = g_WaitVSync->edges != m_Edges;
    m_Edges = g_WaitVSync->edges;
    const TITLE_MENU_EVENTS menu =
        M_Run(edge, Input_Sense(g_Input), Input_HasLogoKey(g_Input));
    if (menu.quit) {
        Scene_Request(SCENE_NONE);
    } else if (
        menu.action == TITLE_MENU_START || menu.action == TITLE_MENU_EXTRA
        || menu.action == TITLE_MENU_DEMO) {
        M_Start(&menu);
    } else if (menu.action != TITLE_MENU_NONE) {
        g_Program.run.request = menu.action;
        Scene_Request(SCENE_NONE);
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
