#include "th02/screens/opening.h"

#include "th02/assets/pictures.h"
#include "th02/assets/scripts.h"
#include "th02/assets/sprites.h"
#include "th02/display/text.h"
#include "th02/screens/scores.h"
#include "th02/screens/shot_select.h"
#include "th02/wait.h"

#include "core/base/cp932.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/logo1.h"
#include "pc98/zun/pi.h"

#include <string.h>

typedef enum {
    OPENING_LOGO,
    OPENING_TITLE,
    OPENING_MENU,
    OPENING_SUSPENDED,
    OPENING_DONE,
    OPENING_SCORES,
    OPENING_MUSIC,
    OPENING_START,
    OPENING_SHOT_FADE_IN,
    OPENING_SHOTS,
    OPENING_SHOT_FADE_OUT,
    OPENING_RETURN_SCORES,
} OPENING_PHASE;

typedef struct {
    ZUN_LOGO1 logo;
    WAIT wait;
    OPENING_PHASE phase;
    uint8_t logo_wait;
    bool quit_pending;
} OPENING_PROGRAM;

typedef struct {
    const OPENING_ASSETS *assets;
    SESSION *session;
    SETTINGS *settings;
    OPTIONS_MENU_SOUND *sound;
    TRAM_CONSOLE *console;
    OPENING_AUDIO audio;
    const BFNT *logo;
    const TITLE_ASSETS *title;
    const SHOT_SELECT_ASSETS *shots;
    const HIGH_SCORES *scores;
    uint8_t next_demo;
    uint8_t last_demo;
    uint8_t clear_attribute;
    HIGH_SCORE_CLEARS clears;
    OPENING_PROGRAM program;
} OPENING;

static OPENING m_Opening;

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

static bool M_Title(void)
{
    for (;;) {
        const TITLE_EVENTS events = Title_Step();
        m_Opening.last_demo = events.demo_num;
        if (m_Opening.audio.title != nullptr) {
            for (size_t i = 0; i < events.audio_count; i++) {
                m_Opening.audio.title(
                    m_Opening.audio.context, &events.audio[i]);
            }
        }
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

static MAIN_MENU_EVENTS M_Scores(const uint16_t keys)
{
    const HIGH_SCORE_VIEW_EVENTS events = Scores_UpdateView(keys);
    if (events.done) {
        m_Opening.program.phase = OPENING_SUSPENDED;
        return Opening_Resume(0);
    }
    M_Delay(events.wait_frames);
    return (MAIN_MENU_EVENTS) {};
}

static MAIN_MENU_EVENTS M_ReturnScores(const uint16_t keys)
{
    const HIGH_SCORE_VIEW_EVENTS events = Scores_UpdateView(keys);
    if (events.done) {
        Video_ShowPage(0);
        Video_AccessPage(0);
        m_Opening.program.phase = OPENING_TITLE;
        M_Title();
    } else {
        M_Delay(events.wait_frames);
    }
    return (MAIN_MENU_EVENTS) {};
}

static MAIN_MENU_EVENTS M_Music(const uint16_t keys)
{
    const MUSIC_ROOM_EVENTS events = MusicRoom_Update(keys);
    if (events.done) {
        m_Opening.program.phase = OPENING_SUSPENDED;
        return Opening_Resume(0);
    }
    if (events.wait_frame) {
        M_Delay(1);
    }
    return (MAIN_MENU_EVENTS) {};
}

static void M_FadeWait(void)
{
    Wait_Edge(&m_Opening.program.wait);
}

static MAIN_MENU_EVENTS M_Shots(const uint16_t keys)
{
    for (;;) {
        const SHOT_SELECT_EVENTS events = ShotSelect_Update(keys);
        if (events.wait == SHOT_SELECT_FRAME) {
            M_Delay(1);
            return (MAIN_MENU_EVENTS) {};
        }
        if (events.wait == SHOT_SELECT_FADE_OUT) {
            ShotSelect_BeginFadeOut();
            m_Opening.program.phase = OPENING_SHOT_FADE_OUT;
            M_FadeWait();
            return (MAIN_MENU_EVENTS) {};
        }
        if (events.wait == SHOT_SELECT_COMPLETE) {
            m_Opening.program.phase = OPENING_SUSPENDED;
            return (MAIN_MENU_EVENTS) { .action = m_Opening.session->stage == 5
                                            ? MAIN_MENU_EXTRA
                                            : MAIN_MENU_START };
        }
    }
}

static MAIN_MENU_EVENTS M_ShotFade(const uint16_t keys)
{
    if (!ShotSelect_VSync()) {
        M_FadeWait();
        return (MAIN_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == OPENING_SHOT_FADE_OUT) {
        return M_Shots(keys);
    }
    ShotSelect_BeginInput();
    m_Opening.program.phase = OPENING_SHOTS;
    return M_Shots(keys);
}

static MAIN_MENU_EVENTS M_MenuEvents(
    MAIN_MENU_EVENTS events, const uint16_t keys)
{
    if ((events.action == MAIN_MENU_START || events.action == MAIN_MENU_EXTRA)
        && m_Opening.shots != nullptr) {
        const SESSION_EVENTS start =
            Session_BeginStart(events.action == MAIN_MENU_EXTRA);
        if (m_Opening.audio.title != nullptr) {
            const TITLE_AUDIO_REQUEST request = { TITLE_FORCE_EFFECT, false,
                                                  (uint8_t)start.force_effect };
            m_Opening.audio.title(m_Opening.audio.context, &request);
        }
        m_Opening.program.phase = OPENING_START;
        M_Delay(start.wait_frames);
        return (MAIN_MENU_EVENTS) {};
    }
    if (events.action == MAIN_MENU_SCORES && m_Opening.scores != nullptr) {
        m_Opening.program.phase = OPENING_SCORES;
        Scores_BeginView(
            m_Opening.scores, m_Opening.settings, &m_Opening.assets->scores,
            events.score_frames);
        return M_Scores(keys);
    } else if (
        events.action == MAIN_MENU_MUSIC
        && m_Opening.assets->music.background.view.pixels != nullptr) {
        m_Opening.program.phase = OPENING_MUSIC;
        MusicRoom_Begin(
            &m_Opening.assets->music, m_Opening.title,
            m_Opening.sound->midi_possible, m_Opening.sound->midi_active,
            m_Opening.audio.music, m_Opening.audio.context);
        return M_Music(keys);
    } else if (events.action == MAIN_MENU_OPTIONS) {
        // MainMenu_Update already drives the options menu itself; this
        // event is only a notice, not a request for main.c to dispatch.
        events.action = MAIN_MENU_NONE;
    } else if (events.action != MAIN_MENU_NONE) {
        m_Opening.program.phase = OPENING_SUSPENDED;
    }
    if (events.wait_frame) {
        M_Delay(1);
    }
    if (events.quit) {
        m_Opening.program.quit_pending = true;
        if (events.wait_frame) {
            events.quit = false;
        } else {
            m_Opening.program.phase = OPENING_DONE;
        }
    }
    return events;
}

static bool M_LogoTick(void)
{
    const bool running = ZunLogo1_Tick(
        &m_Opening.program.logo, g_Video.pages, m_Opening.logo->pixels);
    Video_AccessPage(m_Opening.program.logo.drawing_page);
    Video_ShowPage(m_Opening.program.logo.visible_page);
    return running;
}

static void M_LogoDraw(void)
{
    M_LogoTick();
    ZunLogo1_Palette(
        &m_Opening.program.logo, m_Opening.logo->palette, g_Video.palette);
    m_Opening.program.logo_wait = 2;
}

static void M_BeginProgram(void)
{
    if (m_Opening.last_demo == 0 && m_Opening.audio.title != nullptr) {
        const TITLE_AUDIO_REQUEST request = { .action = TITLE_STOP_SONG };
        m_Opening.audio.title(m_Opening.audio.context, &request);
    }
    memset(&m_Opening.clears, 0, sizeof(m_Opening.clears));
    if (m_Opening.scores != nullptr) {
        Saves_GetClears(m_Opening.scores, &m_Opening.clears);
    }
    Wait_BeginProgram();
    Video_SetSplit(400, 0, 0);
    Video_ShowPage(0);
    Video_AccessPage(0);
    Title_Begin(
        m_Opening.title, m_Opening.last_demo, m_Opening.sound->midi_possible,
        m_Opening.sound->midi_active);
    m_Opening.program.phase = OPENING_TITLE;
}

static MAIN_MENU_EVENTS M_Update(
    const bool reference_edge, const uint16_t keys, const bool skip_logo)
{
    if (m_Opening.program.phase == OPENING_DONE) {
        return (MAIN_MENU_EVENTS) { .quit = true };
    }
    if (m_Opening.program.phase == OPENING_SUSPENDED) {
        return (MAIN_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == OPENING_LOGO) {
        if (!reference_edge || --m_Opening.program.logo_wait != 0) {
            return (MAIN_MENU_EVENTS) {};
        }
        const bool running = M_LogoTick();
        if (running && !skip_logo) {
            M_LogoDraw();
            return (MAIN_MENU_EVENTS) {};
        }
        M_BeginProgram();
    }
    if (!M_WaitReady()) {
        return (MAIN_MENU_EVENTS) {};
    }
    if (m_Opening.program.quit_pending) {
        m_Opening.program.phase = OPENING_DONE;
        return (MAIN_MENU_EVENTS) { .quit = true };
    }
    if (m_Opening.program.phase == OPENING_SCORES) {
        return M_Scores(keys);
    }
    if (m_Opening.program.phase == OPENING_RETURN_SCORES) {
        return M_ReturnScores(keys);
    }
    if (m_Opening.program.phase == OPENING_MUSIC) {
        return M_Music(keys);
    }
    if (m_Opening.program.phase == OPENING_START) {
        Session_FinishStart(m_Opening.session, m_Opening.settings);
        if (m_Opening.audio.save_settings != nullptr) {
            m_Opening.audio.save_settings(m_Opening.audio.context);
        }
        if (m_Opening.console != nullptr) {
            Text_ConsoleClear(m_Opening.console);
        } else {
            Text_Fill(' ', m_Opening.clear_attribute);
        }
        ShotSelect_Begin(
            m_Opening.session, m_Opening.shots,
            m_Opening.session->stage == 5 ? m_Opening.clears.extra
                                          : m_Opening.clears.game);
        m_Opening.program.phase = OPENING_SHOT_FADE_IN;
        M_FadeWait();
        return (MAIN_MENU_EVENTS) {};
    }
    if (m_Opening.program.phase == OPENING_SHOT_FADE_IN
        || m_Opening.program.phase == OPENING_SHOT_FADE_OUT) {
        return M_ShotFade(keys);
    }
    if (m_Opening.program.phase == OPENING_SHOTS) {
        return M_Shots(keys);
    }
    if (m_Opening.program.phase == OPENING_TITLE) {
        if (!M_Title()) {
            return (MAIN_MENU_EVENTS) {};
        }
        MainMenu_Begin(
            m_Opening.session, m_Opening.settings, m_Opening.title,
            m_Opening.assets->reduction, m_Opening.sound, m_Opening.console,
            m_Opening.clears.extra_unlocked, m_Opening.next_demo);
        m_Opening.last_demo = 0;
        m_Opening.program.phase = OPENING_MENU;
    }
    return M_MenuEvents(MainMenu_Update(keys), keys);
}

// Reads CP932 for text into a text RAM field, with the zero terminator
// as part of the field when terminated.
static RESULT M_LoadText(
    const char *const text, const bool terminated,
    const ALLOCATOR *const allocator, TRAM_TEXT *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes) + (terminated ? 1 : 0);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result = Fields_ReadTram(&reader, size, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

// Reads CP932 for text into a graphics text field.
static RESULT M_LoadGraphicsText(
    const char *const text, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, DRAW_TEXT *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result =
        Fields_ReadGlyphs(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

static RESULT M_LoadImage(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    TITLE_IMAGE *const out)
{
    PI_IMAGE image;
    MUST(Pictures_LoadPi(files, path, VFS_STREAM, allocator, &image));
    FAIL_IF(
        image.width > VIDEO_WIDTH || image.height > VIDEO_HEIGHT
            || (image.width & 1) != 0,
        "Unsupported opening image dimensions: %s", path);
    out->view = (TITLE_FLASH_IMAGE) { image.pixels, (int16_t)image.width,
                                      (int16_t)image.height };
    memcpy(out->palette, image.palette, sizeof(out->palette));
    return OK;
}

// The score view's header from OP.EXE: "お名前 得点 STAGE TYPE 日付". Its
// zero terminator is part of the field, which reads past zeros.
static const char m_Header[] =
    "      お名前　　　　　　得点　　　 STAGE  TYPE   日付";

// The score view's shot type names from OP.EXE.
static const char *const m_ShotTypes[] = {
    "高機動",
    "防御",
    "攻撃",
};

static RESULT M_LoadScores(
    VFS *const files, const ALLOCATOR *const allocator,
    HIGH_SCORE_VIEW_ASSETS *const assets)
{
    PATTERN_BANK bank;
    MUST(Sprites_LoadScoreHeader(files, allocator, &bank));
    memcpy(assets->logo, bank.entries, sizeof(assets->logo));

    uint8_t colors[16][3];
    Palette_DefaultColors(colors);
    READER rgb;
    MUST(Vfs_Open(files, "op_h.rgb", VFS_STREAM, &rgb));
    const RESULT loaded = Pictures_ReadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(loaded);
    for (size_t i = 0; i < 16; i++) {
        assets->palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    MUST(M_LoadText(m_Header, true, allocator, &assets->header));
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotTypes); i++) {
        MUST(M_LoadText(
            m_ShotTypes[i], false, allocator, &assets->shot_types[i]));
    }
    return OK;
}

// The shot select's descriptions, prompt, Extra note and cleared mark from
// OP.EXE's table at 0x6f2.
static const char *const m_Shots[] = {
    " 陰陽玉の力を使わない ",
    " 広範囲でかつ機動力に ",
    "　強い高機動力タイプ　",
    " 　靈撃が優れている 　",
    "　 バランスの取れた　 ",
    "　　防御重視タイプ　　",
    " 　陰陽玉の力で戦う   ",
    "　攻撃力が優れている　",
    "　　攻撃重視タイプ　　",
    "靈夢の戦闘スタイルを、下の３つからえらんでね",
    "注）　エキストラステージでは、難易度、プレイヤー、ボム数は変更出来ません",
    "　　　それぞれ、難易度ＥＸＴＲＡ、プレイヤー３人、ボム１個となります    ",
    "  ☆☆ＣＬＥＡＲＥＤ☆☆  ",
};

static RESULT M_LoadShots(
    VFS *const files, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SHOT_SELECT_ASSETS *const assets)
{
    MUST(M_LoadImage(files, "tselect.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "TSELECT.pi must be 640 by 400 pixels");
    static const char *const names[] = { "ts1.pi", "ts2.pi", "ts3.pi" };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        TITLE_IMAGE image;
        MUST(M_LoadImage(files, names[i], allocator, &image));
        FAIL_IF(
            image.view.width != 192 || image.view.height != 144,
            "%s must be 192 by 144 pixels", names[i]);
        assets->portraits[i] = image.view;
    }
    DRAW_TEXT *const fields[] = {
        &assets->descriptions[0][0],
        &assets->descriptions[0][1],
        &assets->descriptions[0][2],
        &assets->descriptions[1][0],
        &assets->descriptions[1][1],
        &assets->descriptions[1][2],
        &assets->descriptions[2][0],
        &assets->descriptions[2][1],
        &assets->descriptions[2][2],
        &assets->choose,
        &assets->extra_note[0],
        &assets->extra_note[1],
        &assets->cleared,
    };
    for (size_t i = 0; i < ARRAY_SIZE(fields); i++) {
        MUST(M_LoadGraphicsText(m_Shots[i], font, allocator, fields[i]));
    }
    return OK;
}

// The music room's 17 menu choices from OP.EXE's table at 0x8e6, 32 bytes
// each.
static const char *const m_MusicChoices[] = {
    "NO.1    東方封魔録　～浄土曼荼羅",
    "NO.2    　 博麗　～Eastern Wind ",
    "NO.3    　   End of Daylight　  ",
    "NO.4    　　　　　幻夢界　　　　",
    "NO.5    ひもろぎ、むらさきにもえ",
    "NO.6    　東方封魔録　～幽幻乱舞",
    "NO.7    　  She's in a temper!! ",
    "NO.8    　  　 やみのちから　　 ",
    "NO.9    　　　　死を賭して　　　",
    "NO.10    　  　 恋色マジック 　 ",
    "NO.11       Complete Darkness   ",
    "NO.12        　　遠野の森　　　 ",
    "NO.13       昔話わんだーらんど  ",
    "NO.14      　 エキストララブ    ",
    "NO.15      戦車むすめのみるゆめ ",
    // A blank row, then the choice that leaves the room.
    "           　　                 ",
    "           　　Ｑｕｉｔ         ",
};

static RESULT M_LoadMusic(
    VFS *const files, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    MUST(M_LoadImage(files, "op3.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "op3.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_MusicChoices); i++) {
        MUST(M_LoadGraphicsText(
            m_MusicChoices[i], font, allocator, &assets->choices[i]));
    }
    return Scripts_LoadMusicComments(
        files, font, allocator, MUSIC_ROOM_TRACK_COUNT,
        MUSIC_ROOM_COMMENT_LINES, &assets->comments[0][0]);
}

// The options menu's three reduce-effects labels from OP.EXE.
static const char *const m_Reduction[] = {
    "演出",
    "　通常  ",
    "一部軽減",
};

static RESULT M_LoadAll(
    VFS *const files, TEXT_FONT *const font, const ALLOCATOR *const allocator,
    OPENING_ASSETS *const assets)
{
    MUST(Sprites_LoadLogo(files, allocator, &assets->logo));
    MUST(Sprites_LoadGaiji(files, VFS_STREAM, &assets->gaiji));
    MUST(M_LoadImage(
        files, "op2.pi", allocator, &assets->title.menu_background));
    MUST(M_LoadImage(
        files, "op.pi", allocator, &assets->title.title_background));
    static const char *const names[] = { "opa.pi", "opb.pi", "opc.pi" };
    for (size_t i = 0; i < ARRAY_SIZE(names); i++) {
        TITLE_IMAGE image;
        MUST(M_LoadImage(files, names[i], allocator, &image));
        assets->title.flash[i] = image.view;
    }

    uint8_t colors[16][3];
    for (size_t i = 0; i < 16; i++) {
        const GFX_COLOR color = assets->title.title_background.palette[i];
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
        assets->title.menu_palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    const DRAW_TEXT_FONT view = Fonts_Graphics(font);
    for (size_t i = 0; i < ARRAY_SIZE(m_Reduction); i++) {
        MUST(M_LoadGraphicsText(
            m_Reduction[i], &view, allocator, &assets->reduction[i]));
    }
    MUST(M_LoadScores(files, allocator, &assets->scores));
    MUST(M_LoadMusic(files, &view, allocator, &assets->music));
    MUST(M_LoadShots(files, &view, allocator, &assets->shots));
    return OK;
}

OPENING_SAMPLE Opening_Sample(void)
{
    return (OPENING_SAMPLE) {
        .menu = MainMenu_Sample(),
        .logo_frame = m_Opening.program.logo.frame,
        .logo = m_Opening.program.phase == OPENING_LOGO,
        .in_menu = m_Opening.program.phase == OPENING_MENU,
    };
}

void Opening_Begin(
    const OPENING_ASSETS *const assets, SESSION *const session,
    SETTINGS *const settings, const HIGH_SCORES *const scores,
    OPTIONS_MENU_SOUND *const sound, TRAM_CONSOLE *const console,
    const OPENING_AUDIO *const audio, const uint8_t next_demo)
{
    memset(&m_Opening, 0, sizeof(m_Opening));
    Title_Init();
    Session_CancelStart();
    MainMenu_Init();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Init();
    m_Opening.assets = assets;
    m_Opening.session = session;
    m_Opening.settings = settings;
    m_Opening.sound = sound;
    m_Opening.console = console;
    if (audio != nullptr) {
        m_Opening.audio = *audio;
    }
    m_Opening.logo = &assets->logo;
    m_Opening.title = &assets->title;
    m_Opening.shots = assets->shots.background.view.pixels != nullptr
        ? &assets->shots
        : nullptr;
    m_Opening.clear_attribute = console != nullptr ? console->attribute : 0xe1;
    m_Opening.next_demo = next_demo;
    m_Opening.scores = scores;
    ZunLogo1_Init(&m_Opening.program.logo, g_Video.pages);
    Video_AccessPage(m_Opening.program.logo.drawing_page);
    Video_ShowPage(m_Opening.program.logo.visible_page);
    M_LogoDraw();
}

void Opening_BeginProgram(void)
{
    memset(&m_Opening.program, 0, sizeof(m_Opening.program));
    Session_CancelStart();
    MainMenu_Init();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Reset();
    m_Opening.next_demo = (uint8_t)(m_Opening.session->demo_num % 3 + 1);
    M_BeginProgram();
}

void Opening_BeginDemoReturn(const uint16_t keys)
{
    Opening_BeginProgram();
    if (m_Opening.scores != nullptr) {
        Palette_SetTone(100);
        Scores_BeginView(
            m_Opening.scores, m_Opening.settings, &m_Opening.assets->scores,
            350);
        m_Opening.program.phase = OPENING_RETURN_SCORES;
        M_ReturnScores(keys);
    }
}

void Opening_DemoStarted(const uint8_t demo)
{
    m_Opening.last_demo = demo;
}

OPENING_EVENTS Opening_Update(
    const bool reference_edge, const uint16_t keys, const bool skip_logo)
{
    const MAIN_MENU_EVENTS menu = M_Update(reference_edge, keys, skip_logo);
    return (OPENING_EVENTS) {
        .menu = menu,
        .hide_text = m_Opening.program.phase == OPENING_LOGO,
    };
}

MAIN_MENU_EVENTS Opening_Resume(const uint16_t keys)
{
    if (m_Opening.program.phase != OPENING_SUSPENDED) {
        return (MAIN_MENU_EVENTS) {};
    }
    m_Opening.program.phase = OPENING_MENU;
    return M_MenuEvents(MainMenu_Resume(keys), keys);
}

void Opening_Shutdown(void)
{
    memset(&m_Opening, 0, sizeof(m_Opening));
    Title_Init();
    Session_CancelStart();
    MainMenu_Init();
    ShotSelect_Init();
    Scores_InitView();
    MusicRoom_Init();
}

RESULT Opening_Load(
    VFS *const files, TEXT_FONT *const font, const ALLOCATOR *const allocator,
    OPENING_ASSETS *const assets)
{
    memset(assets, 0, sizeof(*assets));
    OPENING_ASSETS staged;
    memset(&staged, 0, sizeof(staged));
    MUST(M_LoadAll(files, font, allocator, &staged));
    *assets = staged;
    assets->title.glyphs = &assets->gaiji;
    return OK;
}
