#include "th02/scenes/select.h"

#include "th02/assets/loaders/saves.h"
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

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/hook.h"
#include "shell/game/files.h"

#include <string.h>

typedef enum {
    SHOT_SELECT_READ,
    SHOT_SELECT_OLD_FIRST,
    SHOT_SELECT_OLD_SECOND,
    SHOT_SELECT_OLD_THIRD,
    SHOT_SELECT_NEW_COPY,
    SHOT_SELECT_NEW_DESCRIPTION,
    SHOT_SELECT_NEW_PICTURE,
    SHOT_SELECT_TAIL,
    SHOT_SELECT_DONE,
} SHOT_SELECT_PHASE;

typedef enum {
    SHOT_SELECT_INPUT,
    SHOT_SELECT_FRAME,
    SHOT_SELECT_FADE_OUT,
    SHOT_SELECT_COMPLETE,
} SHOT_SELECT_WAIT;

// Names what the scene waits for between steps.
typedef enum {
    M_FADE_IN,
    M_CHOOSE,
    M_FADE_OUT,
} M_STAGE;

typedef struct {
    SESSION *session;
    const SELECT_ASSETS *assets;
    PALETTE_FADE fade;
    uint16_t keys;
    uint16_t input_locked;
    uint16_t input_delay;
    int8_t selection;
    SHOT_SELECT_PHASE phase;
    bool right_animation;
    M_STAGE stage;
    WAIT wait;
} SHOT_SELECT;

static const int16_t m_Left[3] = { 16, 224, 432 };
static const int16_t m_Top[3] = { 128, 224, 128 };
static const int16_t m_DescriptionTop[3] = { 296, 136, 296 };

static SHOT_SELECT m_Select;

static void M_Text(
    const FONTS_TEXT *const text, const int16_t left, const int16_t top,
    const uint8_t color)
{
    Draw_Text(text->glyphs, text->count, left, top, color | 0x20);
}

static void M_Panel(
    const int16_t left, const int16_t top, const int16_t right,
    const int16_t bottom, const uint8_t color)
{
    Draw_ChargerSetColor(color);
    Draw_RoundBoxFill(g_DrawClip, left + 8, top + 8, right + 8, bottom + 8, 8);
    Draw_ChargerSetColor(0);
    Draw_RoundBoxFill(g_DrawClip, left, top, right, bottom, 8);
    Draw_ChargerDisable();
}

static void M_Header(
    const SESSION *const session, const SELECT_ASSETS *const assets)
{
    M_Panel(128, 16, 512, 48, 12);
    M_Text(&assets->choose, 144, 24, 12);
    if (session->stage == STAGE_EXTRA) {
        M_Panel(16, 48, 624, 96, 12);
        M_Text(&assets->extra_note[0], 32, 56, 15);
        M_Text(&assets->extra_note[1], 32, 72, 15);
    }
}

static void M_PictureRender(
    const SELECT_ASSETS *const assets, const uint8_t selection,
    const int16_t left, const int16_t top)
{
    ASSERT(selection < 3);
    ASSERT(g_DrawGrcg->mode == 0);
    const PICTURE_VIEW *const image = &assets->portraits[selection];
    Video_PutImage8(
        g_DrawClip, image->pixels, image->width, image->height, left, top);
}

static void M_DarkenRender(const int16_t left, const int16_t top)
{
    ASSERT(left >= 0 && (left & 7) == 0 && left + 192 <= VIDEO_WIDTH);
    ASSERT(top >= 0 && top + 144 <= VIDEO_HEIGHT);
    Draw_ChargerSetColor(0);
    for (int32_t y = 0; y < 144; y++) {
        const uint32_t row = (uint32_t)(top + y) * 80 + left / 8;
        for (uint32_t byte = 0; byte < 24; byte++) {
            Draw_MaskByte(row + byte, (y & 1) != 0 ? 0xaa : 0x55, 0);
        }
    }
    Draw_ChargerDisable();
}

static void M_BackgroundRender(const uint8_t selection, const bool highlight)
{
    ASSERT(selection < 3);
    ASSERT(g_DrawGrcg->mode == 0);
    Video_RestoreRect16(
        m_Left[selection] + (highlight ? 192 : 0),
        m_Top[selection] + (highlight ? 8 : 0), 16, 144);
    Video_RestoreRect16(
        m_Left[selection] + (highlight ? 8 : 0),
        m_Top[selection] + (highlight ? 144 : 0), 192, highlight ? 8 : 10);
}

static void M_DescriptionRender(
    const SELECT_ASSETS *const assets, const uint8_t selection,
    const uint8_t color)
{
    ASSERT(color < 16);
    ASSERT(selection < 3);
    M_Panel(
        m_Left[selection], m_DescriptionTop[selection], m_Left[selection] + 192,
        m_DescriptionTop[selection] + 64, color);
    for (size_t i = 0; i < 3; i++) {
        M_Text(
            &assets->descriptions[selection][i], m_Left[selection] + 8,
            m_DescriptionTop[selection] + 8 + i * 16, color);
    }
}

static void M_BeginRender(
    SESSION *const session, const SELECT_ASSETS *const assets,
    const bool cleared[3])
{
    ASSERT(g_DrawGrcg->mode == 0);
    Palette_SetTone(0);
    Video_AccessPage(0);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Video_PutImage8(
        g_DrawClip, assets->background.view.pixels,
        assets->background.view.width, assets->background.view.height, 0, 0);
    Draw_ChargerDisable();
    Video_CopyPage(1);
    Video_AccessPage(0);
    for (size_t i = 0; i < 3; i++) {
        if (cleared[i]) {
            M_Text(&assets->cleared, 16 + i * 208, 112, 15);
        }
    }
    M_PictureRender(assets, 0, 24, 136);
    M_PictureRender(assets, 1, 224, 224);
    M_PictureRender(assets, 2, 440, 136);
    session->shot_type = SHOT_TYPE_DEFENSE;
    M_DarkenRender(24, 136);
    M_DarkenRender(440, 136);
    M_DescriptionRender(assets, 0, 7);
    M_DescriptionRender(assets, 1, 12);
    M_DescriptionRender(assets, 2, 7);
    M_Header(session, assets);
}

static void M_Description(const uint8_t color)
{
    ASSERT(!m_Select.fade.active);
    M_DescriptionRender(m_Select.assets, m_Select.selection, color);
}

static void M_Background(const bool highlight)
{
    ASSERT(!m_Select.fade.active);
    M_BackgroundRender(m_Select.selection, highlight);
}

static void M_Picture(const bool offset)
{
    ASSERT(!m_Select.fade.active);
    M_PictureRender(
        m_Select.assets, m_Select.selection,
        m_Left[m_Select.selection] + (offset ? 8 : 0),
        m_Top[m_Select.selection] + (offset ? 8 : 0));
}

static void M_Darken(const bool offset)
{
    ASSERT(!m_Select.fade.active);
    M_DarkenRender(
        m_Left[m_Select.selection] + (offset ? 8 : 0),
        m_Top[m_Select.selection] + (offset ? 8 : 0));
}

static SHOT_SELECT_WAIT M_Frame(const SHOT_SELECT_PHASE next)
{
    m_Select.phase = next;
    return SHOT_SELECT_FRAME;
}

static SHOT_SELECT_WAIT M_Start(const bool right)
{
    m_Select.right_animation = right;
    if (right) {
        M_Background(false);
    } else {
        M_Description(7);
    }
    return M_Frame(SHOT_SELECT_OLD_FIRST);
}

static SHOT_SELECT_WAIT M_Finish(void)
{
    if ((m_Select.keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
        m_Select.session->shot_type = (uint8_t)m_Select.selection;
        m_Select.phase = SHOT_SELECT_DONE;
        return SHOT_SELECT_FADE_OUT;
    }
    return M_Frame(SHOT_SELECT_TAIL);
}

// Starts input on the middle choice after the black-in fade.
static void M_BeginInput(void)
{
    m_Select.keys = m_Select.input_locked = m_Select.input_delay = 0;
    m_Select.selection = 1;
    m_Select.phase = SHOT_SELECT_READ;
    m_Select.right_animation = false;
}

// Runs one loop for keys.
static SHOT_SELECT_WAIT M_Choose(const uint16_t keys)
{
    ASSERT(m_Select.selection >= 0 && m_Select.selection < 3);
    switch (m_Select.phase) {
    case SHOT_SELECT_READ:
        m_Select.keys = keys;
        if (m_Select.input_locked != 0) {
            return M_Frame(SHOT_SELECT_TAIL);
        }
        if ((keys & GAME_KEY_LEFT) != 0) {
            return M_Start(false);
        }
        if ((keys & GAME_KEY_RIGHT) != 0) {
            return M_Start(true);
        }
        return M_Finish();
    case SHOT_SELECT_OLD_FIRST:
        if (m_Select.right_animation) {
            M_Picture(true);
        } else {
            M_Background(false);
        }
        return M_Frame(SHOT_SELECT_OLD_SECOND);
    case SHOT_SELECT_OLD_SECOND:
        if (m_Select.right_animation) {
            M_Description(7);
        } else {
            M_Picture(true);
        }
        return M_Frame(SHOT_SELECT_OLD_THIRD);
    case SHOT_SELECT_OLD_THIRD:
        M_Darken(true);
        m_Select.selection = m_Select.right_animation //
            ? (int8_t)((m_Select.selection + 1) % 3)
            : m_Select.selection == 0 //
                ? 2
                : m_Select.selection - 1;
        return M_Frame(SHOT_SELECT_NEW_COPY);
    case SHOT_SELECT_NEW_COPY:
        M_Background(true);
        return M_Frame(SHOT_SELECT_NEW_DESCRIPTION);
    case SHOT_SELECT_NEW_DESCRIPTION:
        M_Description(12);
        return M_Frame(SHOT_SELECT_NEW_PICTURE);
    case SHOT_SELECT_NEW_PICTURE:
        M_Picture(false);
        if (!m_Select.right_animation
            && (m_Select.keys & GAME_KEY_RIGHT) != 0) {
            return M_Start(true);
        }
        return M_Finish();
    case SHOT_SELECT_TAIL:
        m_Select.input_locked = m_Select.keys;
        if (m_Select.input_locked != 0) {
            m_Select.input_delay = (uint16_t)(m_Select.input_delay + 1u);
            if (m_Select.input_delay > 30) {
                m_Select.input_locked = 0;
            }
        } else {
            m_Select.input_delay = 0;
        }
        m_Select.phase = SHOT_SELECT_READ;
        return SHOT_SELECT_INPUT;
    case SHOT_SELECT_DONE:
        return SHOT_SELECT_COMPLETE;
    }
    ASSERT(false);
    return SHOT_SELECT_COMPLETE;
}

static void M_StartGame(void)
{
    SESSION *const session = &g_Program.run.session;
    Audio_FadeSong(15);
    Hook_Call(PROGRAM_EVENT_START, session);
    Scene_Request(
        session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_GAMEPLAY);
}

static void M_Step(const uint16_t keys)
{
    if (m_Select.stage != M_CHOOSE) {
        if (!Palette_FadeVSync(&m_Select.fade)) {
            Wait_Edge(&m_Select.wait);
            return;
        }
        if (m_Select.stage == M_FADE_IN) {
            M_BeginInput();
            m_Select.stage = M_CHOOSE;
        }
    }
    while (true) {
        const SHOT_SELECT_WAIT wait = M_Choose(keys);
        if (wait == SHOT_SELECT_FRAME) {
            Wait_Delay(&m_Select.wait, 1);
            return;
        }
        if (wait == SHOT_SELECT_FADE_OUT) {
            Palette_BeginFade(&m_Select.fade, PALETTE_BLACK_OUT, 1);
            m_Select.stage = M_FADE_OUT;
            Wait_Edge(&m_Select.wait);
            return;
        }
        if (wait == SHOT_SELECT_COMPLETE) {
            M_StartGame();
            return;
        }
    }
}

// Draws the selection with the mode's clear flags and starts the
// black-in fade.
static RESULT M_Begin(SCENE)
{
    SESSION *const session = &g_Program.run.session;
    Session_FinishStart(session, &g_Settings);
    g_Program.run.save_settings = true;
    Text_ConsoleClear(&g_Program.display.console);
    HIGH_SCORE_CLEARS clears;
    memset(&clears, 0, sizeof(clears));
    Saves_GetClears(&g_Program.run.scores, &clears);
    memset(&m_Select, 0, sizeof(m_Select));
    m_Select.session = session;
    m_Select.assets = &g_Program.assets.select;
    M_BeginRender(
        session, m_Select.assets,
        session->stage == STAGE_EXTRA ? clears.extra : clears.game);
    Palette_BeginFade(&m_Select.fade, PALETTE_BLACK_IN, 2);
    Wait_Edge(&m_Select.wait);
    return OK;
}

static void M_Update(void)
{
    if (Wait_Ready(&m_Select.wait, nullptr, 0)) {
        Wait_Cancel(&m_Select.wait);
        M_Step(Input_Sense(g_Input));
    }
}

static const char *const m_ShotSelectImages[] = {
    "ts1.pi",
    "ts2.pi",
    "ts3.pi",
};

// The descriptions, prompt, Extra note and cleared mark, in field order.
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

// Loads tselect.pi, the three portraits and the texts.
static RESULT M_Load(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, SELECT_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(
        files, "tselect.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "TSELECT.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotSelectImages); i++) {
        PICTURE image;
        MUST(Pictures_LoadPicture(
            files, m_ShotSelectImages[i], allocator, &image));
        FAIL_IF(
            image.view.width != 192 || image.view.height != 144,
            "%s must be 192 by 144 pixels", m_ShotSelectImages[i]);
        assets->portraits[i] = image.view;
    }
    FONTS_TEXT *const fields[] = {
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
        MUST(Fonts_LoadText(font, m_Shots[i], allocator, fields[i]));
    }
    return OK;
}

static RESULT M_Init(void)
{
    const FONTS_GLYPH_LOADER font =
        Fonts_GetGlyphLoader(&g_Program.display.font);
    return M_Load(
        Shell_GetFiles(), &font, Arena_Allocator(&g_Program.assets.arena),
        &g_Program.assets.select);
}

const SCENE_STRATEGY g_SceneSelect = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
