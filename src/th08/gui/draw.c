#include "th08/gui/draw.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/enemy.h"
#include "th08/engine_config.h"
#include "th08/gui/state.h"
#include "th08/playfield.h"
#include "th08/replay.h"
#include "th08/scene.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"
#include "th08/spell_card.h"
#include "th08/strings.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/x87.h"

#include <stdio.h>
#include <string.h>

#define M_DRAW_PRIORITY 17
#define M_MAX_POWER 128
#define M_FRAME_Z 0.49f
#define M_FRAME_ITEM_Z 0.48f
#define M_ICON_Z 0.46f
#define M_FRAME_SIDE 13
#define M_FRAME_EDGE 14
#define M_FRAME_ITEM 15 // the background of a value
#define M_LIFE_ICON 10
#define M_BOMB_ICON 11
#define M_FRONT_SCRIPT 0x600
#define M_TILE_SCRIPT                                                          \
    (ASCII_CAPTURE_SPRITE + 3) // and the next, in a checkerboard
#define M_BOSS_BAR_ALPHA_STEP 4
#define M_BOSS_BAR_ALPHA_RISE_END 0xfc
#define M_BOSS_BAR_ALPHA_MAX 0xff
#define M_BOSS_HEALTH_RISE 0.01f
#define M_BOSS_HEALTH_FALL 0.02f
#define M_RANK_COLOR COLOR_ARGB(0xff, 0xff, 0x80, 0x80)
#define M_SCORE_COLOR COLOR_ARGB(0xff, 0xd0, 0xd0, 0xff)
#define M_FINAL_COLOR COLOR_ARGB(0xff, 0xff, 0xff, 0x80)

static CHAIN_ELEM m_Elem;
static GUI_DRAW m_Draw;
const GUI_DRAW *const g_GuiDraw = &m_Draw;

static const uint32_t m_TimerColors[] = {
    COLOR_ARGB(0x00, 0xa0, 0xd0, 0xff),
    COLOR_ARGB(0x00, 0xa0, 0x80, 0xff),
    COLOR_ARGB(0x00, 0xe0, 0x80, 0xc0),
    COLOR_ARGB(0x00, 0xff, 0x40, 0x40),
};

// The rows of values whose background the HUD draws, under the score.
static const float m_ItemRows[] = {
    88.0f, 104.0f, 136.0f, 152.0f, 168.0f, 184.0f,
};

static const STRING m_Ranks[] = {
    STRING_STAGE_CLEAR_EASY,  STRING_STAGE_CLEAR_NORMAL,
    STRING_STAGE_CLEAR_HARD,  STRING_STAGE_CLEAR_LUNATIC,
    STRING_STAGE_CLEAR_EXTRA, STRING_STAGE_CLEAR_PHANTASM,
};

// The penalties of 3 to 6 lives a game starts with.
static const STRING m_Penalties[] = {
    STRING_STAGE_CLEAR_PENALTY_3,
    STRING_STAGE_CLEAR_PENALTY_4,
    STRING_STAGE_CLEAR_PENALTY_5,
    STRING_STAGE_CLEAR_PENALTY_6,
};

static GFX_COLOR M_DrawColor(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
}

static ANM_DRAW M_ScreenDraw(const ANM_VIEW view)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_Playfield->viewport, view);
    draw.depth_test = GFX_DEPTH_ALWAYS;
    return draw;
}

// Fills a rectangle of screen pixels with colors at its corners.
static void M_Gradient(
    const float x0, const float y0, const float x1, const float y1,
    const float depth, const uint32_t left_top, const uint32_t right_top,
    const uint32_t left_bottom, const uint32_t right_bottom)
{
    const GFX_VERTEX vertices[4] = {
        { { x0, y0, depth }, M_DrawColor(left_top), {} },
        { { x1, y0, depth }, M_DrawColor(right_top), {} },
        { { x1, y1, depth }, M_DrawColor(right_bottom), {} },
        { { x0, y1, depth }, M_DrawColor(left_bottom), {} },
    };
    GFX_VIEW view = GfxView_GetScreen();
    view.pretransformed = true;
    view.id = ANM_VIEW_SCREEN;
    Gfx_SetView(&view);
    Gfx_DrawQuad(
        &(GFX_STATE) { .blend = GFX_BLEND_ALPHA, .alpha_test = true }, nullptr,
        vertices, 0);
}

// Draws a bar that is light at its top and dark at its bottom.
static void M_Bar(
    const float x0, const float y0, const float x1, const float y1,
    const uint32_t light, const uint32_t dark)
{
    M_Gradient(x0, y0, x1, y1, 0.0f, light, light, dark, dark);
}

// Formats minutes from midnight as the clock of the night shows them.
static void M_AddTime(VEC3 pos, const int32_t minutes)
{
    const int32_t hours = minutes / 60;
    const STRING half =
        hours < 12 ? STRING_STAGE_CLEAR_PM : STRING_STAGE_CLEAR_AM;
    Ascii_AddFormat(
        pos, g_Strings[STRING_STAGE_CLEAR_TIME], g_Strings[half], hours % 12,
        minutes % 60);
}

// Draws the share of the stage's gauge frames that frames is, in percent
// with two decimals.
static void M_DrawGaugeShare(
    const VEC3 pos, const STRING format, const int32_t frames)
{
    const int32_t total = g_Session->gauge.frames;
    const int32_t whole = total != 0 ? frames * 100 / total : 0;
    const int32_t hundredths = total != 0 ? frames * 10000 / total % 100 : 0;
    Ascii_AddFormat(pos, g_Strings[format], whole, hundredths);
}

// Draws the night's bonuses for the final stages.
static void M_DrawFinalBonuses(VEC3 *const cursor)
{
    cursor->y += 16.0f;
    Ascii_SetColor(M_FINAL_COLOR);
    const int32_t lives = X87_Ftol(g_Session->player.lives);
    Ascii_AddFormat(
        *cursor, g_Strings[STRING_STAGE_CLEAR_PLAYER], lives * 2500000);
    cursor->y += 16.0f;
    const int32_t bombs = X87_Ftol(g_Session->player.bombs);
    Ascii_AddFormat(
        *cursor, g_Strings[STRING_STAGE_CLEAR_BOMB], bombs * 500000);
    if (g_Session->run.stage != STAGE_6B) {
        return;
    }
    const int32_t last = g_Gui->stage_clear.end_time;
    cursor->y += 16.0f;
    Ascii_AddFormat(
        *cursor, g_Strings[STRING_STAGE_CLEAR_LAST_TIME], last / 60 % 12,
        last % 60);
    cursor->y += 16.0f;
    Ascii_AddString(*cursor, g_Strings[STRING_STAGE_CLEAR_NIGHT_BONUS]);
    cursor->y += 16.0f;
    Ascii_AddFormat(
        *cursor, "        %8d0", (12 - g_Session->night.clock) * 2000000);
}

static void M_DrawStageClear(void)
{
    const int32_t stage = g_Session->run.stage;
    VEC3 cursor = { 120.0f, 96.0f, 0.0f };
    if (g_EngineConfig->gui_layout.align_stage_clear) {
        const size_t length = strlen(g_Strings[STRING_STAGE_CLEAR_BONUS]);
        cursor.x = (float)(200 - (int32_t)length * 8);
    }
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x40));
    if (stage < STAGE_6A) {
        Ascii_AddString(cursor, g_Strings[STRING_STAGE_CLEAR_TITLE]);
    } else {
        if (stage >= STAGE_6B) {
            cursor.y -= 16.0f;
        }
        Ascii_AddString(cursor, g_Strings[STRING_STAGE_CLEAR_ALL_CLEAR]);
    }
    cursor.y += 32.0f;
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_STAGE_CLEAR_BONUS], g_Gui->stage_clear.bonus);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff));
    Ascii_AddFormat(
        cursor, g_Strings[STRING_STAGE_CLEAR_POINT],
        g_Gui->stage_clear.point_items * 5000);
    cursor.y += 16.0f;
    Ascii_SetColor(M_SCORE_COLOR);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_STAGE_CLEAR_GRAZE],
        g_Gui->stage_clear.graze * 50);
    cursor.y += 16.0f;
    Ascii_AddFormat(
        cursor, g_Strings[STRING_STAGE_CLEAR_TIME_ORBS],
        g_Gui->stage_clear.time_orbs * 100);
    const int32_t low = g_Session->gauge.low_frames;
    const int32_t high = g_Session->gauge.high_frames;
    cursor.y += 32.0f;
    M_DrawGaugeShare(cursor, STRING_STAGE_CLEAR_LOW_GAUGE, low);
    cursor.y += 16.0f;
    M_DrawGaugeShare(cursor, STRING_STAGE_CLEAR_HIGH_GAUGE, high);
    const bool practice = g_Session->run.in_practice || Replay_IsPractice();
    if (stage >= STAGE_6A && !practice) {
        M_DrawFinalBonuses(&cursor);
    }
    cursor.y += 32.0f;
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty >= 0 && difficulty < (int32_t)ARRAY_SIZE(m_Ranks)) {
        Ascii_SetColor(M_RANK_COLOR);
        Ascii_AddString(cursor, g_Strings[m_Ranks[difficulty]]);
    }
    if (difficulty < DIFFICULTY_EXTRA && !g_Session->run.in_practice) {
        cursor.y += 16.0f;
        const int32_t lives = g_Settings->lives;
        if (lives >= 3 && lives <= 6) {
            Ascii_SetColor(M_RANK_COLOR);
            Ascii_AddString(cursor, g_Strings[m_Penalties[lives - 3]]);
            cursor.y += 16.0f;
        }
    }
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_STAGE_CLEAR_TOTAL], g_Gui->stage_clear.total);
    if (stage > STAGE_5) {
        return;
    }
    cursor.y += 40.0f;
    cursor.x = 120.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xdf, 0xdf, 0xdf));
    M_AddTime(cursor, g_Gui->stage_clear.start_time);
    cursor.x += 99.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xaf, 0xaf, 0xaf));
    Ascii_AddString(cursor, ">>");
    cursor.x += 34.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x8f, 0x8f));
    M_AddTime(cursor, g_Gui->stage_clear.counted);
    Ascii_SetColor(COLOR_WHITE);
}

static void M_DrawMsg(void)
{
    if (g_Gui->msg.script < 0) {
        return;
    }
    const float height = g_Gui->msg.timer.current < GUI_BOX_OPEN_FRAMES
        ? Timer_GetFloat(&g_Gui->msg.timer) * 48.0f / 60.0f
        : 48.0f;
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    // Each side draws its portrait in front last.
    const ANM_VM *const portraits = g_Gui->msg.portraits;
    for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i += 2) {
        const bool second_behind = portraits[i].pos.z >= portraits[i + 1].pos.z;
        Anm_DrawUnrotated(&portraits[second_behind ? i : i + 1], &draw);
        Anm_DrawUnrotated(&portraits[second_behind ? i + 1 : i], &draw);
    }
    if (g_Gui->msg.text_box_shown) {
        const float x = g_Playfield->area.x;
        M_Gradient(
            x + 16.0f, 384.0f, x + 384.0f - 16.0f, 384.0f + height, 0.0f,
            COLOR_ARGB(0xd0, 0x00, 0x00, 0x00),
            COLOR_ARGB(0xd0, 0x00, 0x00, 0x00),
            COLOR_ARGB(0x90, 0x00, 0x00, 0x00),
            COLOR_ARGB(0x90, 0x00, 0x00, 0x00));
    }
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(&g_Gui->msg.lines[i], &draw);
    }
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(&g_Gui->msg.nameplates[i], &draw);
    }
}

static void M_DrawBossBar(const ANM_DRAW *const draw)
{
    const uint32_t alpha = m_Draw.boss_bar_alpha << 24;
    const float shown = m_Draw.boss_health_shown;
    M_Bar(
        64.0f, 19.0f, shown * 320.0f + 64.0f, 23.0f, alpha | 0xffffffu,
        alpha | 0x202060u);
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        const float start = g_Gui->boss.sections[i].start;
        const float end = g_Gui->boss.sections[i].end;
        // A section at start 0 is unused; one past the shown health is
        // not drawn.
        if (start == 0.0f || end >= shown) {
            continue;
        }
        const float top = shown < start ? shown : start;
        const int32_t color = g_Gui->boss.sections[i].color;
        M_Bar(
            end * 320.0f + 64.0f, 19.0f, top * 320.0f + 64.0f, 23.0f,
            alpha | ((uint32_t)color & 0xffffffu),
            alpha | ((uint32_t)(color >> 2) & 0x3f3f3fu));
    }
    Anm_DrawUnrotated(&m_Draw.sprites[GUI_HUD_BOSS_BAR], draw);
    const int32_t lives = g_Gui->boss.lives;
    const float shrink = lives <= 5 ? 2.0f : 1.0f;
    for (int32_t i = 0; i < lives; i++) {
        M_Bar(
            (float)i * 26.0f / (float)lives + 35.0f, 19.0f,
            (float)(i + 1) * 26.0f / (float)lives + 35.0f - shrink, 23.0f,
            alpha | (uint32_t)(0xffffff - i * 0xff / 9), alpha | 0x202020u);
    }
    const int32_t seconds = g_Gui->boss.seconds;
    const int32_t level = seconds >= 20 //
        ? 0
        : seconds >= 10 //
            ? 1
            : seconds >= 5 //
                ? 2
                : 3;
    Ascii_SetColor(alpha | m_TimerColors[level]);
    const int32_t shown_seconds = seconds > 99 ? 99 : seconds;
    if (m_Draw.boss_seconds_drawn != seconds) {
        if (shown_seconds < 3) {
            Sound_PlayEffect(SOUND_EFFECT_TIMEOUT_2);
        } else if (shown_seconds < 10) {
            Sound_PlayEffect(SOUND_EFFECT_TIMEOUT);
        }
    }
    Ascii_AddFormat((VEC3) { 384.0f, 16.0f, 0.0f }, "%.2d", shown_seconds);
    Ascii_SetColor(COLOR_WHITE);
    m_Draw.boss_seconds_drawn = seconds;
    // The first boss's followers, and its count, under its name.
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    if (!Scene_IsOpen(SCENE_PAUSE) && !g_Session->run.out_of_lives
        && !g_Session->fight.deathbomb_freeze && boss != nullptr) {
        Ascii_SetScale(1.0f, 1.0f);
        Ascii_AddNumberPopupBrief(
            (VEC3) { 2.0f, 29.0f, 0.0f }, Enemy_CountFollowers(boss),
            boss->followers.count, COLOR_ARGB(0xff, 0xf0, 0xf0, 0x0f));
    }
}

static void M_DrawBanners(void)
{
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    for (int32_t i = 0; i < GUI_TRACK_TITLE_COUNT; i++) {
        draw.part = (uint32_t)i;
        Anm_Draw(&g_Gui->titles.tracks[i], &draw);
    }
    draw.part = 0;
    Anm_Draw(&g_Gui->titles.time, &draw);
    Anm_Draw(&g_Gui->clock, &draw);
    if (g_Gui->loading.icon.sprite >= 0) {
        Anm_DrawUnrotated(&g_Gui->loading.icon, &draw);
        // The 3D draws refresh a VM's matrix, so they draw copies.
        ANM_VM bar = g_Gui->loading.bar;
        Anm_DrawProjected3D(&bar, &draw);
        for (int32_t i = 0; i < GUI_LOADING_TRAIL_COUNT; i++) {
            ANM_VM trail = g_Gui->loading.trail[i];
            draw.part = (uint32_t)i + 1;
            Anm_DrawProjected3D(&trail, &draw);
        }
        draw.part = 0;
        if (g_Gui->loading.caption.sprite >= 0) {
            ANM_VM caption = g_Gui->loading.caption;
            caption.pos = (VEC3) { 304.0f, 448.0f, 0.0f };
            Anm_DrawUnrotated(&caption, &draw);
        }
    }
    if (m_Draw.tiles_running != 0) {
        for (int32_t i = 0; i < GUI_TILE_COUNT; i++) {
            draw.part = (uint32_t)i;
            Anm_DrawProjected3D(&m_Draw.tiles[i], &draw);
        }
        draw.part = 0;
    }
    if (g_Gui->msg.script < 0
        && (int32_t)g_Gui->boss.present + (int32_t)m_Draw.boss_bar > 0) {
        M_DrawBossBar(&draw);
    }
    Anm_DrawUnrotated(&g_Gui->clock_step, &draw);
}

static void M_HudSprite(
    const int32_t index, const float x, const float y, const float z,
    ANM_DRAW *const draw)
{
    ANM_VM *const vm = &m_Draw.sprites[index];
    vm->pos = (VEC3) { x, y, z };
    Anm_DrawUnrotated(vm, draw);
    draw->part++;
}

// Draws score, nine digits, and its continues, up to 9, after it.
static void M_DrawScore(
    const float y, const uint32_t score, const uint8_t continues)
{
    VEC3 pos = { 488.0f, y, 0.0f };
    Ascii_AddFormat(pos, "%.9d", (int32_t)score);
    pos.x += 117.0f;
    Ascii_AddFormat(pos, "%1d", continues > 9 ? 9 : continues);
}

// Draws count, a half-width slash and of, as the point items and the time
// orbs show them.
static void M_DrawFraction(const float y, const int32_t count, const int32_t of)
{
    VEC3 pos = { 488.0f, y, 0.0f };
    pos.x += (float)(Ascii_AddFormatLen(pos, "%d", count) * 13);
    Ascii_SetScale(0.5f, 1.0f);
    Ascii_AddString(pos, "/");
    Ascii_SetScale(1.0f, 1.0f);
    pos.x += 6.0f;
    Ascii_AddFormat(pos, "%d", of);
}

// Draws the backgrounds of the values: the two scores, the rows under them
// and the corner under the frame rate.
static void M_DrawHudItems(ANM_DRAW *const draw)
{
    for (size_t i = 0; i < 2; i++) {
        const float y = i == 0 ? 40.0f : 56.0f;
        M_HudSprite(M_FRAME_ITEM, 480.0f, y, M_FRAME_Z, draw);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_ItemRows); i++) {
        M_HudSprite(M_FRAME_ITEM, 480.0f, m_ItemRows[i], M_FRAME_ITEM_Z, draw);
    }
    M_HudSprite(M_FRAME_ITEM, 512.0f, 464.0f, M_FRAME_ITEM_Z, draw);
}

// Draws the frame around the play area and its labels.
static void M_DrawHudFrame(ANM_DRAW *const draw)
{
    for (float y = 0.0f; y < 464.0f; y += 32.0f) {
        M_HudSprite(M_FRAME_SIDE, 0.0f, y, M_FRAME_Z, draw);
    }
    for (float x = 416.0f; x < 624.0f; x += 32.0f) {
        for (float y = 16.0f; y < 464.0f; y += 32.0f) {
            M_HudSprite(M_FRAME_SIDE, x, y, M_FRAME_Z, draw);
        }
    }
    for (float x = 0.0f; x < 624.0f; x += 128.0f) {
        M_HudSprite(M_FRAME_EDGE, x, 0.0f, M_FRAME_Z, draw);
        M_HudSprite(M_FRAME_EDGE, x, 464.0f, M_FRAME_Z, draw);
    }
    Anm_DrawUnrotated(&m_Draw.sprites[0], draw);
    Anm_Draw(&m_Draw.sprites[1], draw);
    for (int32_t i = 2; i <= 9; i++) {
        Anm_DrawUnrotated(&m_Draw.sprites[i], draw);
    }
    Anm_DrawUnrotated(&g_Gui->difficulty, draw);
}

// Tells whether the original draws the whole HUD this frame: while the
// frame's script runs, for the redraw frames and on every frame when the
// engine config asks for it. Other frames it draws
// only the backgrounds of the values over the screen it kept, which the
// port draws again, so they lie over the frame.
static bool M_RedrawsHud(void)
{
    const ANM_VM *const side = &m_Draw.sprites[M_FRAME_SIDE];
    return (side->script != nullptr && side->pc >= 0)
        || m_Draw.redraw_frames != 0 || g_EngineConfig->gui_layout.redraw_hud;
}

// Adds what this frame draws of the Player and Spell rows to the frames
// the screen keeps. Under a whole redraw, the frame covers the rows'
// backgrounds.
static void M_AddRowDraw(const bool redraws)
{
    uint8_t rows = 0;
    if (!redraws && m_Draw.lives_frames != 0) {
        rows |= GUI_ROWS_LIVES;
    }
    if (!redraws && m_Draw.bombs_frames != 0) {
        rows |= GUI_ROWS_BOMBS;
    }
    if (g_Session->fight.last_spell == SESSION_LAST_SPELL_RUNNING
        && g_SpellCard->active) {
        rows |= GUI_ROWS_NULLITY;
    }
    if (m_Draw.row_draw_count == GUI_ROW_DRAWS_MAX) {
        memmove(
            m_Draw.row_draws, &m_Draw.row_draws[1],
            sizeof(m_Draw.row_draws) - sizeof(m_Draw.row_draws[0]));
        m_Draw.row_draw_count--;
    }
    m_Draw.row_draws[m_Draw.row_draw_count++] = rows;
}

// Draws the stars of rows, over their backgrounds when backgrounds, and
// the Nullity stamp when rows has it.
static void M_DrawRows(
    ANM_DRAW *const draw, const uint8_t rows, const bool backgrounds)
{
    if ((rows & GUI_ROWS_LIVES) != 0) {
        if (backgrounds) {
            M_HudSprite(M_FRAME_ITEM, 480.0f, 88.0f, M_FRAME_ITEM_Z, draw);
        }
        const int32_t lives = X87_Ftol(g_Session->player.lives);
        float x = 488.0f;
        for (int32_t i = 0; i < lives; i++, x += 16.0f) {
            M_HudSprite(M_LIFE_ICON, x, 88.0f, M_ICON_Z, draw);
        }
    }
    if ((rows & GUI_ROWS_BOMBS) != 0) {
        if (backgrounds) {
            M_HudSprite(M_FRAME_ITEM, 480.0f, 104.0f, M_FRAME_ITEM_Z, draw);
        }
        const int32_t bombs = X87_Ftol(g_Session->player.bombs);
        float x = 488.0f;
        for (int32_t i = 0; i < bombs; i++, x += 16.0f) {
            M_HudSprite(M_BOMB_ICON, x, 104.0f, M_ICON_Z, draw);
        }
    }
    if ((rows & GUI_ROWS_NULLITY) != 0) {
        Anm_DrawUnrotated(&g_Gui->lives_bombs_overlay, draw);
        draw->part++;
    }
}

static void M_DrawHud(void)
{
    Playfield_SetViewport(true);
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    const bool redraws = M_RedrawsHud();
    if (redraws) {
        M_DrawHudItems(&draw);
        M_DrawHudFrame(&draw);
        m_Draw.lives_frames = 2;
        m_Draw.bombs_frames = 2;
        m_Draw.row_draw_count = 0;
        m_Draw.time_orbs_frames = 2;
    } else {
        M_DrawHudFrame(&draw);
        M_DrawHudItems(&draw);
    }
    if (m_Draw.lives_frames != 0 || m_Draw.bombs_frames != 0) {
        M_AddRowDraw(redraws);
    }
    M_DrawRows(&draw, GUI_ROWS_LIVES | GUI_ROWS_BOMBS, false);
    for (int32_t i = 0; i < m_Draw.row_draw_count; i++) {
        M_DrawRows(&draw, m_Draw.row_draws[i], true);
    }
    for (float x = 32.0f; x < 368.0f; x += 128.0f) {
        M_HudSprite(M_FRAME_EDGE, x, 464.0f, M_FRAME_Z, &draw);
    }
    M_DrawScore(56.0f, g_Session->score.shown, g_Session->stats.continues_used);
    M_DrawScore(40.0f, g_Session->score.high, g_Session->score.high_continues);
    Ascii_AddFormat(
        (VEC3) { 488.0f, 152.0f, 0.0f }, "%d", g_Session->player.graze_total);
    M_DrawFraction(
        168.0f, g_Session->player.point_items_total,
        g_Session->player.next_extend_items);
    if (m_Draw.time_orbs_frames != 0 || g_EngineConfig->gui_layout.redraw_hud) {
        m_Draw.time_orbs_shown = g_Session->night.time_orbs;
    }
    const int32_t orbs = m_Draw.time_orbs_shown;
    const int32_t needed = g_Session->night.time_orbs_needed;
    if (orbs >= needed) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xf0, 0xc0));
    }
    M_DrawFraction(184.0f, orbs, needed);
    Ascii_SetColor(COLOR_WHITE);
    const int32_t power = X87_Ftol(g_Session->player.power);
    if (power > 0) {
        const float right = (float)(power + 488);
        M_Gradient(
            488.0f, 136.0f, right, 152.0f, 0.1f,
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff));
    }
    if (power < M_MAX_POWER) {
        Ascii_AddFormat((VEC3) { 488.0f, 136.0f, 0.0f }, "%d", power);
    } else {
        Ascii_AddString((VEC3) { 488.0f, 136.0f, 0.0f }, "MAX");
    }
    if (m_Draw.lives_frames != 0) {
        m_Draw.lives_frames--;
    }
    if (m_Draw.bombs_frames != 0) {
        m_Draw.bombs_frames--;
    }
    if (m_Draw.time_orbs_frames != 0) {
        m_Draw.time_orbs_frames--;
    }
}

// Adds text at pos. With center_notices and a base, centers it on base's
// center there moved by offset, measured at 13 pixels a glyph at the
// current scale.
static void M_DrawNoticeText(
    VEC3 pos, const char *const base, const char *const text,
    const float offset)
{
    if (g_EngineConfig->gui_layout.center_notices && base != nullptr) {
        const float advance = 13.0f * g_AsciiText->scale_x;
        const float center =
            pos.x + (float)strlen(base) * advance / 2.0f + offset;
        pos.x = center - (float)strlen(text) * advance / 2.0f;
    }
    Ascii_AddString(pos, text);
}

// Draws text at the narrow style of the later notices.
static void M_DrawNarrow(
    const VEC3 pos, const char *const base, const char *const text,
    const float offset)
{
    Ascii_SetScale(0.9f, 1.0f);
    Ascii_SetGlyphWidth(11);
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xb0, 0xff));
    M_DrawNoticeText(pos, base, text, offset);
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1.0f, 1.0f);
    Ascii_SetGlyphWidth(13);
}

static void M_DrawNotice(void)
{
    const GUI_POPUP *const notice = &g_Gui->popups.notice;
    if (!notice->shown) {
        return;
    }
    switch (g_Gui->popups.notice_kind) {
    case GUI_NOTICE_FULL_POWER:
        Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xb0, 0xff));
        M_DrawNoticeText(
            notice->pos, "Full Power Mode!",
            g_Strings[STRING_NOTICE_FULL_POWER], 15.5f);
        Ascii_SetColor(COLOR_WHITE);
        break;
    case GUI_NOTICE_CHERRY_MAX:
        Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xb0, 0xff));
        Ascii_AddString(notice->pos, g_Strings[STRING_NOTICE_CHERRY_MAX]);
        Ascii_SetColor(COLOR_WHITE);
        break;
    case GUI_NOTICE_BORDER_START:
        M_DrawNarrow(
            notice->pos, nullptr, g_Strings[STRING_NOTICE_BORDER_START], 0.0f);
        break;
    case GUI_NOTICE_BORDER_BONUS: {
        char text[32];
        snprintf(
            text, sizeof(text), g_Strings[STRING_NOTICE_BORDER_BONUS],
            notice->value);
        M_DrawNarrow(notice->pos, nullptr, text, 0.0f);
        break;
    }
    case GUI_NOTICE_SPELL_BONUS_FAILED:
        M_DrawNarrow(
            notice->pos, "Spell Bonus Failed",
            g_Strings[STRING_NOTICE_SPELL_FAILED], 13.5f);
        break;
    case GUI_NOTICE_LAST_SPELL_FAILED:
        M_DrawNarrow(
            notice->pos, "Last Spell Failed",
            g_Strings[STRING_NOTICE_LAST_SPELL_FAILED], 18.5f);
        break;
    default:
        break;
    }
}

static void M_DrawPopups(void)
{
    Ascii_SetInArena(true);
    if (g_Gui->popups.bonus.shown) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x80));
        Ascii_AddFormat(
            g_Gui->popups.bonus.pos, g_Strings[STRING_BONUS_POPUP],
            g_Gui->popups.bonus.value);
        Ascii_SetColor(COLOR_WHITE);
    }
    M_DrawNotice();
    if (g_Gui->popups.spell_bonus.shown) {
        const char *const base = "Spell Card Bonus!";
        VEC3 pos = {
            (384.0f - (float)strlen(base) * 14.0f) / 2.0f + 32.0f,
            80.0f,
            g_Gui->popups.spell_bonus.pos.z,
        };
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
        M_DrawNoticeText(pos, base, g_Strings[STRING_SPELL_BONUS_NOTICE], 8.5f);
        pos.y += 16.0f;
        char buffer[32];
        snprintf(
            buffer, sizeof(buffer), "+%d", g_Gui->popups.spell_bonus.value);
        pos.x = (384.0f - (float)strlen(buffer) * 28.0f) / 2.0f + 32.0f;
        Ascii_SetScale(2.0f, 2.0f);
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        Ascii_AddString(pos, buffer);
        Ascii_SetScale(1.0f, 1.0f);
        Ascii_SetColor(COLOR_WHITE);
    }
    Ascii_SetInArena(false);
}

static void M_UpdateBossBar(void)
{
    ANM_VM *const bar = &m_Draw.sprites[GUI_HUD_BOSS_BAR];
    if (g_Gui->boss.present) {
        if (m_Draw.boss_bar == GUI_BOSS_BAR_HIDDEN) {
            bar->pending_interrupt = 1;
            m_Draw.boss_bar = GUI_BOSS_BAR_APPEARING;
            m_Draw.boss_bar_alpha = 0;
        } else {
            if (bar->stopped) {
                m_Draw.boss_bar = GUI_BOSS_BAR_SHOWN;
            }
            if (m_Draw.boss_bar_alpha < M_BOSS_BAR_ALPHA_RISE_END) {
                m_Draw.boss_bar_alpha += M_BOSS_BAR_ALPHA_STEP;
            } else {
                m_Draw.boss_bar_alpha = M_BOSS_BAR_ALPHA_MAX;
            }
        }
    } else if (m_Draw.boss_bar != GUI_BOSS_BAR_HIDDEN) {
        if (m_Draw.boss_bar <= GUI_BOSS_BAR_SHOWN) {
            bar->pending_interrupt = 2;
            m_Draw.boss_bar = GUI_BOSS_BAR_LEAVING;
        }
        // From 0xff, the alpha passes 3 and wraps below 0.
        if (m_Draw.boss_bar_alpha > 0) {
            m_Draw.boss_bar_alpha -= M_BOSS_BAR_ALPHA_STEP;
        } else {
            m_Draw.boss_bar_alpha = 0;
        }
        // The bar still waits at the stop of its shown state until the
        // interrupt runs, so a shown bar hides on the frame it leaves.
        if (bar->stopped) {
            m_Draw.boss_bar = GUI_BOSS_BAR_HIDDEN;
            m_Draw.boss_health_shown = 0.0f;
            m_Draw.boss_bar_alpha = 0;
        }
    }
    if (m_Draw.boss_bar >= GUI_BOSS_BAR_SHOWN) {
        const float health = g_Gui->boss.health;
        float *const shown = &m_Draw.boss_health_shown;
        if (health > *shown) {
            *shown += M_BOSS_HEALTH_RISE;
            if (health < *shown) {
                *shown = health;
            }
        } else if (health < *shown) {
            *shown -= M_BOSS_HEALTH_FALL;
            if (health > *shown) {
                *shown = health;
            }
        }
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (g_Gui->stage_clear.shown != 0) {
        M_DrawStageClear();
    }
    M_DrawMsg();
    M_DrawBanners();
    M_DrawHud();
    M_DrawPopups();
    if (m_Draw.redraw_frames != 0 && !Scene_IsOpen(SCENE_PAUSE)) {
        m_Draw.redraw_frames--;
    }
    return CHAIN_CONTINUE;
}

RESULT Gui_RegisterDraw(void)
{
    Chain_InitElem(&m_Elem, M_Draw, nullptr);
    return Chain_AddDraw(&m_Elem, M_DRAW_PRIORITY);
}

void Gui_RemoveDraw(void)
{
    Chain_Remove(&m_Elem);
}

void Gui_ResetDraw(void)
{
    memset(&m_Draw, 0, sizeof(m_Draw));
}

void Gui_StartHud(void)
{
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        Anm_StartScript(&m_Draw.sprites[i], i + M_FRONT_SCRIPT);
    }
}

void Gui_RedrawHud(const int32_t frames)
{
    m_Draw.redraw_frames = frames;
}

void Gui_RedrawLives(const int32_t frames)
{
    m_Draw.lives_frames = frames;
}

void Gui_RedrawBombs(const int32_t frames)
{
    m_Draw.bombs_frames = frames;
}

void Gui_RedrawTimeOrbs(const int32_t frames)
{
    m_Draw.time_orbs_frames = frames;
}

void Gui_HideBossBar(void)
{
    m_Draw.boss_bar = GUI_BOSS_BAR_HIDDEN;
    m_Draw.boss_health_shown = 0.0f;
}

void Gui_StepHud(void)
{
    if (g_Gui->msg.script < 0) {
        M_UpdateBossBar();
    }
    Anm_StepVms(m_Draw.sprites, GUI_SPRITE_COUNT);
}

void Gui_StartTiles(void)
{
    for (int32_t y = 0; y < GUI_TILE_ROWS; y++) {
        for (int32_t x = 0; x < GUI_TILE_COLUMNS; x++) {
            ANM_VM *const tile = &m_Draw.tiles[y * GUI_TILE_COLUMNS + x];
            Anm_StartScript(tile, ((y + x) & 1) + M_TILE_SCRIPT);
            tile->int_vars[4] = y + x * 2;
            tile->pos.x = (float)x * 32.0f - 0.5f + 16.0f;
            tile->pos.y = (float)y * 32.0f - 0.5f + 16.0f;
            tile->pos.z = 0.0f;
            tile->uv_scroll_x = (float)x * 32.0f / 512.0f;
            tile->uv_scroll_y = (float)y * 32.0f / 512.0f;
        }
    }
    m_Draw.tiles_running = GUI_TILE_COUNT;
}

void Gui_StepTiles(void)
{
    if (m_Draw.tiles_running != 0) {
        int32_t running = GUI_TILE_COUNT;
        for (int32_t i = 0; i < GUI_TILE_COUNT; i++) {
            if (Anm_Step(&m_Draw.tiles[i])) {
                running--;
            }
        }
        m_Draw.tiles_running = running;
    }
}

void Gui_StopTiles(void)
{
    m_Draw.tiles_running = 0;
}
