#include "th01/scenes/route_select.h"

#include "th01/assets.h"
#include "th01/game_manager.h"
#include "th01/program.h"
#include "th01/scale2x.h"
#include "th01/session.h"
#include "th01/sound.h"
#include "th01/stage.h"

#include "core/base/assert.h"

#include <string.h>

typedef enum {
    ROUTE_SELECT_DONE,
    ROUTE_SELECT_INITIAL_WAIT,
    ROUTE_SELECT_CHOOSE,
    ROUTE_SELECT_REPEAT_WAIT,
} ROUTE_SELECT_PHASE;

typedef struct {
    const char *text;
    int16_t left;
    int16_t top;
    uint8_t color;
} ROUTE_LINE;

typedef struct {
    ROUTE_SELECT_PHASE phase;
    uint8_t selection;
    bool holding_up;
    bool holding_down;
} ROUTE_SELECT;

static ROUTE_SELECT m_Selection;

static const ROUTE_LINE m_Lines[] = {
    { "ＲＯＵＮＤ　１　ＣＬＥＡＲ", 64, 64, 7 },
    { "Ｃｏｎｇｒａｔｕｌａｔｉｏｎ！！", 32, 96, 7 },
    { "Ｓｅｌｅｃｔ　ｎｅｘｔ　Ｒｏｕｎｄ", 32, 180, 7 },
    { "魔界へ", 256, 250, 1 },
    { "地獄へ", 256, 300, 3 },
};

static void M_Palette(const uint8_t route)
{
    Palette_SetColor(
        &g_Palette, route == SESSION_ROUTE_MAKAI ? 1 : 3, 15, 15, 15);
    Palette_SetColor(&g_Palette, route == SESSION_ROUTE_MAKAI ? 3 : 1, 9, 9, 9);
}

static void M_Draw(const ROUTE_SELECT_ASSETS *const assets)
{
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &g_Palette.saved.colors[color][component];
            if (*value > 0) {
                *value -= 4;
            }
        }
    }
    for (int32_t component = 0; component < 3; component++) {
        g_Palette.saved.colors[7][component] = 15;
    }
    Palette_Set(&g_Palette, &g_Palette.saved);
    Video_SelectDrawingPage(1);
    Video_Clear(0);
    const GAME_TEXT_STYLE style = { .clear_background = true };
    for (int32_t line = 0; line < 5; line++) {
        GameText_Draw(
            assets->font, m_Lines[line].text, 0, line * 32, m_Lines[line].color,
            &style);
    }
    Video_SelectDrawingPage(0);
    M_Palette(0);
    for (int32_t line = 0; line < 5; line++) {
        const int16_t width = (int16_t)(strlen(m_Lines[line].text) / 3 * 16);
        Scale2x_Copy(
            m_Lines[line].left, m_Lines[line].top, 0, (int16_t)(line * 32),
            width, 16);
    }
    Video_Copy(0, (GFX_RECT) { 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT }, 1, 0, 0);
    Sprite_PtnPut(assets->stage, ORB_FIRST_IMAGE, -1, 128, 250);
}

RESULT RouteSelect_LoadFont(
    const FONT_ROM *const rom, const ALLOCATOR *const allocator,
    GAME_TEXT_FONT *const out)
{
    char characters[256] = "";
    size_t used = 0;
    for (int32_t line = 0; line < 5; line++) {
        const size_t size = strlen(m_Lines[line].text);
        ASSERT(used + size < sizeof(characters));
        memcpy(characters + used, m_Lines[line].text, size + 1);
        used += size;
    }
    return GameText_Load(rom, characters, allocator, out);
}

RESULT RouteSelect_ValidateAssets(const ROUTE_SELECT_ASSETS *const assets)
{
    FAIL_IF(
        assets->font == nullptr || assets->stage == nullptr
            || assets->makai == nullptr || assets->jigoku == nullptr,
        "Missing route selection assets");
    FAIL_IF(
        assets->stage->pixels == nullptr
            || assets->stage->count <= ORB_FIRST_IMAGE,
        "Missing route cursor sprite");
    FAIL_IF(
        assets->makai->id != 1 || assets->jigoku->id != 2
            || assets->makai->layouts.stages == nullptr
            || assets->jigoku->layouts.stages == nullptr,
        "Missing cached route groups");
    for (int32_t line = 0; line < 5; line++) {
        // Every static route label uses three-byte UTF-8 fullwidth scalars.
        for (const uint8_t *p = (const uint8_t *)m_Lines[line].text; *p != 0;
             p += 3) {
            const uint32_t cp = ((uint32_t)(p[0] & 15) << 12)
                | ((uint32_t)(p[1] & 63) << 6) | (p[2] & 63);
            const GAME_TEXT_GLYPH *const glyph =
                GameText_Find(assets->font, cp);
            FAIL_IF(
                glyph == nullptr || glyph->width != 16,
                "Missing fullwidth route glyph");
        }
    }
    return OK;
}

// Polls input only at completed fifty-count or five-count waits; a held
// confirm and the paused-Return shot still count.
static bool M_Resume(
    const ROUTE_SELECT_ASSETS *const assets, const INPUT_SAMPLE *const raw)
{
    while (true) {
        switch (m_Selection.phase) {
        case ROUTE_SELECT_DONE:
            return true;
        case ROUTE_SELECT_INITIAL_WAIT:
            if (!VSyncIrq_DelayReady(50)) {
                return false;
            }
            m_Selection.phase = ROUTE_SELECT_CHOOSE;
            break;
        case ROUTE_SELECT_CHOOSE: {
            if (GameInput_SenseGame(raw, false)) {
                Player_Hit();
            }
            if ((g_GameInput->up && !m_Selection.holding_up)
                || (g_GameInput->down && !m_Selection.holding_down)) {
                Sprite_Restore16(
                    128, m_Selection.selection == 0 ? 250 : 300, 32, 32);
                m_Selection.selection ^= 1;
                Sprite_PtnPut(
                    assets->stage, ORB_FIRST_IMAGE, -1, 128,
                    m_Selection.selection == 0 ? 250 : 300);
                M_Palette(m_Selection.selection);
            }
            m_Selection.holding_up = g_GameInput->up;
            m_Selection.holding_down = g_GameInput->down;
            if (g_GameInput->shot || g_GameInput->ok) {
                Sound_Effect(SOUND_EFFECT_CONFIRM);
                StageGroup_Activate(
                    m_Selection.selection == 0 //
                        ? assets->makai
                        : assets->jigoku);
                g_Session.route = m_Selection.selection;
                g_Stage.cleared = true;
                Player_Hit();
                m_Selection.phase = ROUTE_SELECT_DONE;
                return true;
            }
            m_Selection.phase = ROUTE_SELECT_REPEAT_WAIT;
            break;
        }
        case ROUTE_SELECT_REPEAT_WAIT:
            if (!VSyncIrq_DelayReady(5)) {
                return false;
            }
            m_Selection.phase = ROUTE_SELECT_CHOOSE;
            break;
        }
    }
}

// Reuses count1 at once for the initial fifty-count wait.
static bool M_Start(
    const ROUTE_SELECT_ASSETS *const assets, const INPUT_SAMPLE *const raw)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
    m_Selection.phase = ROUTE_SELECT_INITIAL_WAIT;
    M_Draw(assets);
    GameInput_ResetGame();
    return M_Resume(assets, raw);
}

static ROUTE_SELECT_ASSETS M_Assets(void)
{
    const GAMEPLAY_ASSETS *const a = &g_Assets->gameplay;
    return (ROUTE_SELECT_ASSETS) {
        .font = &a->route_font,
        .stage = &a->boss_stage,
        .makai = &a->groups[1],
        .jigoku = &a->groups[2],
    };
}

static void M_Close(void)
{
    GameManager_EndRouteSelect();
    Scene_Pop();
}

static RESULT M_Init(void)
{
    memset(&m_Selection, 0, sizeof(m_Selection));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    const ROUTE_SELECT_ASSETS assets = M_Assets();
    if (M_Start(&assets, g_Tick->raw)) {
        M_Close();
    }
    return OK;
}

static void M_Update(void)
{
    if (g_Tick->reference_edge) {
        VSyncIrq_Edge();
    }
    const ROUTE_SELECT_ASSETS assets = M_Assets();
    if (M_Resume(&assets, g_Tick->raw)) {
        M_Close();
    }
}

const SCENE_STRATEGY g_SceneRouteSelect = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
