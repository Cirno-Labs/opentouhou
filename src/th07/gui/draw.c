#include "th07/gui/draw.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/enemy.h"
#include "th07/game_manager.h"
#include "th07/gui/gui.h"
#include "th07/saves.h"
#include "th07/sound.h"
#include "th07/strings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/math/x87.h"
#include "stg/translation.h"

#include <stdio.h>
#include <string.h>

#define M_DRAW_PRIORITY 12
#define M_SCORE_DIGIT_SPRITE 0x84
#define M_MAX_POWER 128
#define M_FRAME_Z 0.49f
#define M_FRAME_ITEM_Z 0.48f
#define M_ICON_Z 0.46f
#define M_FRAME_SIDE 12
#define M_FRAME_EDGE 13
#define M_LIFE_ICON 9
#define M_BOMB_ICON 10
#define M_FRONT_SCRIPT 0x600
#define M_TILE_SCRIPT 0x726 // and 0x727, in a checkerboard
#define M_BOSS_BAR_ALPHA_STEP 4
#define M_BOSS_BAR_ALPHA_RISE_END 0xfc
#define M_BOSS_BAR_ALPHA_MAX 0xff
#define M_BOSS_HEALTH_RISE 0.01f
#define M_BOSS_HEALTH_FALL 0.02f

static CHAIN_ELEM m_Elem;
static GUI_DRAW m_Draw;
const GUI_DRAW *const g_GuiDraw = &m_Draw;

static GFX_COLOR M_DrawColor(const uint32_t color)
{
    return (GFX_COLOR) { (uint8_t)(color >> 16), (uint8_t)(color >> 8),
                         (uint8_t)color, (uint8_t)(color >> 24) };
}

static ANM_DRAW M_ScreenDraw(const ANM_VIEW view)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = Anm_GetScreenView(g_GameManager.camera.viewport, view);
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
    GFX_VIEW view = GfxView_Screen();
    view = GfxView_OffsetPixels(&view, 0.5f, 0.5f);
    view.id = ANM_VIEW_SCREEN;
    Gfx_SetView(&view);
    Gfx_DrawQuad(
        &(GFX_STATE) { .blend = GFX_BLEND_ALPHA }, nullptr, vertices, 0);
}

// Draws a bar that is light at its top and dark at its bottom.
static void M_Bar(
    const float x0, const float y0, const float x1, const float y1,
    const uint32_t light, const uint32_t dark)
{
    M_Gradient(x0, y0, x1, y1, 0.0f, light, light, dark, dark);
}

// Draws vm moved by its pos_offset.
static void M_DrawOffset(const ANM_VM *const vm, const ANM_DRAW *const draw)
{
    ANM_VM moved = *vm;
    moved.pos = Vec3_Add(vm->pos, vm->pos_offset);
    Anm_DrawUnrotated(&moved, draw);
}

static void M_DrawStageClear(void)
{
    if (g_Gui->stage_clear.state == GUI_STAGE_CLEAR_NONE) {
        return;
    }
    const GAME_MANAGER *const gm = &g_GameManager;
    VEC3 cursor = { 144.0f, 128.0f, 0.0f };
    if (Translation_HasBaseTsa()) {
        cursor.x = 200.0f - (float)strlen(g_Strings[STRING_CLEAR_STAGE]) * 8.0f;
    }
    Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x40));
    const STRING title = gm->run.stage < STAGE_6 //
        ? STRING_STAGE_CLEAR_TITLE
        : STRING_ALL_CLEAR_TITLE;
    Ascii_AddString(cursor, g_Strings[title]);
    cursor.y += 32.0f;
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_STAGE], gm->run.stage * 1000000);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff));
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_POINT],
        g_Gui->stage_clear.point_items * 50000);
    cursor.y += 16.0f;
    Ascii_SetColor(COLOR_ARGB(0xff, 0xd0, 0xd0, 0xff));
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_GRAZE], g_Gui->stage_clear.graze * 500);
    cursor.y += 16.0f;
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_CHERRY], g_Gui->stage_clear.cherry * 10);
    if (Gui_StageClearCountsLivesAndBombs()) {
        cursor.y += 16.0f;
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x80));
        Ascii_AddFormat(
            cursor, g_Strings[STRING_CLEAR_PLAYER],
            X87_Ftol(gm->player.lives) * 20000000);
        cursor.y += 16.0f;
        Ascii_AddFormat(
            cursor, g_Strings[STRING_CLEAR_BOMB],
            X87_Ftol(gm->player.bombs) * 4000000);
    }
    cursor.y += 32.0f;
    static const STRING ranks[] = {
        STRING_CLEAR_EASY,    STRING_CLEAR_NORMAL, STRING_CLEAR_HARD,
        STRING_CLEAR_LUNATIC, STRING_CLEAR_EXTRA,  STRING_CLEAR_PHANTASM,
    };
    if (gm->run.difficulty >= 0 && gm->run.difficulty < DIFFICULTY_COUNT) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        Ascii_AddString(cursor, g_Strings[ranks[gm->run.difficulty]]);
    }
    cursor.y += 16.0f;
    if (gm->run.difficulty < DIFFICULTY_EXTRA && !gm->mode.in_practice
        && (gm->run.start_lives == 3 || gm->run.start_lives == 4)) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        const STRING penalty = gm->run.start_lives == 3
            ? STRING_CLEAR_PENALTY_HALF
            : STRING_CLEAR_PENALTY_FIFTH;
        Ascii_AddString(cursor, g_Strings[penalty]);
        cursor.y += 16.0f;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_AddFormat(
        cursor, g_Strings[STRING_CLEAR_TOTAL], g_Gui->stage_clear.total);
}

static void M_DrawMsg(void)
{
    if (g_Gui->msg.script < 0
        || (g_GameManager.run.stage == STAGE_6
            && (g_Gui->msg.script == 1 || g_Gui->msg.script == 11))) {
        return;
    }
    const float height = g_Gui->msg.timer.current < GUI_BOX_OPEN_FRAMES
        ? Timer_AsFloat(&g_Gui->msg.timer) * 48.0f / 60.0f
        : 48.0f;
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    Anm_DrawUnrotated(&g_Gui->msg.portraits[0], &draw);
    // Only the boss's portrait moves by its offset.
    M_DrawOffset(&g_Gui->msg.portraits[1], &draw);
    const float x = g_GameManager.play_area.x;
    M_Gradient(
        x + 16.0f, 384.0f, x + 384.0f - 16.0f, 384.0f + height, 0.0f,
        COLOR_ARGB(0xd0, 0x00, 0x00, 0x00), COLOR_ARGB(0xd0, 0x00, 0x00, 0x00),
        COLOR_ARGB(0x90, 0x00, 0x00, 0x00), COLOR_ARGB(0x90, 0x00, 0x00, 0x00));
    for (int32_t i = 0; i < GUI_MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(&g_Gui->msg.lines[i], &draw);
    }
    // base_tsa's bosstitle_line_order binhacks render the two nameplate
    // lines (name and title) in the opposite order.
    const bool reversed = Translation_HasBaseTsa();
    for (int32_t i = 0; i < GUI_MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(
            &g_Gui->msg.nameplates[reversed ? GUI_MSG_LINE_COUNT - 1 - i : i],
            &draw);
    }
}

static void M_DrawDigit(
    ANM_VM *const vm, const int32_t digit, const ANM_DRAW *const draw)
{
    vm->sprite_data = Anm_GetSpriteEntry(M_SCORE_DIGIT_SPRITE + digit);
    Anm_DrawUnrotated(vm, draw);
}

// Draws count, up to 99, after a gap of gap pixels: its tens unless 0,
// then its units.
static void M_DrawCount(
    ANM_VM *const vm, const float gap, int32_t count,
    const ANM_DRAW *const draw)
{
    if (count > 99) {
        count = 99;
    }
    vm->pos.x += gap;
    if (count / 10 != 0) {
        M_DrawDigit(vm, count / 10, draw);
    }
    vm->pos.x += 7.0f;
    M_DrawDigit(vm, count % 10, draw);
}

// Draws the bonus of the running spell card, then its captures and its
// attempts.
static void M_DrawSpellScore(const ANM_DRAW *const draw)
{
    ANM_VM *const digit = &m_Draw.spell_score_digit;
    int32_t score =
        g_Enemies->spell_card.bonus + g_Enemies->spell_card.graze_bonus;
    if (!g_Enemies->spell_card.capturable) {
        score = 0;
    }
    digit->pos = m_Draw.spell_score_bar.pos;
    digit->pos.x -= 40.0f;
    bool shown = false;
    for (int32_t divisor = 10000000; divisor > 0; divisor /= 10) {
        const int32_t value = score / divisor;
        if (value != 0) {
            shown = true;
        }
        if (shown || divisor == 1) {
            M_DrawDigit(digit, value, draw);
        }
        digit->pos.x += 7.0f;
        score %= divisor;
    }
    int32_t captures;
    int32_t attempts;
    Saves_GetSpellCardRecord(g_Enemies->spell_card.index, &captures, &attempts);
    M_DrawCount(digit, 36.0f, captures, draw);
    M_DrawCount(digit, 14.0f, attempts, draw);
}

static void M_DrawBossBar(const ANM_DRAW *const draw)
{
    static const uint32_t timer_colors[] = {
        COLOR_ARGB(0x00, 0xa0, 0xd0, 0xff),
        COLOR_ARGB(0x00, 0xa0, 0x80, 0xff),
        COLOR_ARGB(0x00, 0xe0, 0x80, 0xc0),
        COLOR_ARGB(0x00, 0xff, 0x40, 0x40),
    };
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
    const uint32_t timer_color = timer_colors[level];
    Ascii_SetColor(alpha | timer_color);
    const int32_t shown_seconds = seconds > 99 ? 99 : seconds;
    if (shown_seconds < 10 && m_Draw.boss_seconds_drawn != seconds) {
        Sound_Queue(SOUND_TIMEOUT);
    }
    Ascii_AddFormat((VEC3) { 384.0f, 16.0f, 0.0f }, "%.2d", shown_seconds);
    Ascii_SetColor(COLOR_WHITE);
    m_Draw.boss_seconds_drawn = seconds;
}

static void M_DrawBanners(void)
{
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    for (int32_t i = 0; i < GUI_TITLE_COUNT; i++) {
        draw.part = (uint32_t)i;
        Anm_Draw(&g_Gui->banners.titles[i], &draw);
    }
    draw.part = 0;
    if (g_Gui->banners.bomb_portrait.shown) {
        Anm_DrawUnrotated(&g_Gui->banners.bomb_portrait, &draw);
        Anm_DrawUnrotated(&g_Gui->banners.bomb_glow, &draw);
        Anm_Draw(&g_Gui->banners.bomb_frame, &draw);
    }
    if (g_Gui->banners.spell_portrait.shown) {
        M_DrawOffset(&g_Gui->banners.spell_portrait, &draw);
        Anm_DrawUnrotated(&g_Gui->banners.spell_glow, &draw);
        Anm_Draw(&g_Gui->banners.spell_frame, &draw);
    }
    if (g_Gui->banners.bomb_name.shown) {
        m_Draw.bomb_bar.pos = g_Gui->banners.bomb_name.pos;
        Anm_DrawUnrotated(&m_Draw.bomb_bar, &draw);
        Anm_Draw(&g_Gui->banners.bomb_name, &draw);
    }
    if (g_Gui->banners.spell_name.shown) {
        m_Draw.spell_bar.pos = g_Gui->banners.spell_name.pos;
        Anm_DrawUnrotated(&m_Draw.spell_bar, &draw);
        Anm_Draw(&g_Gui->banners.spell_name, &draw);
        Anm_DrawUnrotated(&m_Draw.spell_score_bar, &draw);
        draw.interpolate = false;
        M_DrawSpellScore(&draw);
        draw.interpolate = true;
    }
    if (g_Gui->loading.icon.sprite >= 0) {
        Anm_DrawUnrotated(&g_Gui->loading.icon, &draw);
        Anm_DrawUnrotated(&g_Gui->loading.snapshot, &draw);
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

// Draws score, nine digits from 100000000 at a smaller scale, and the
// continues after it.
static void M_DrawScore(
    const float y, const uint32_t score, const uint8_t continues)
{
    VEC3 pos = { 496.0f, y, 0.0f };
    if (score < 100000000) {
        Ascii_AddFormat(pos, "%.8d", (int32_t)score);
        pos.x += 112.0f;
        Ascii_AddFormat(pos, "%1d", continues);
        return;
    }
    Ascii_SetScale(1.0f, 0.9f);
    Ascii_AddFormat(pos, "%.9d", (int32_t)score);
    // Nine digits 14 wide at the 0.9 scale; the product is one ulp below
    // 113.4f.
    pos.x += 126.0f * 0.9f;
    Ascii_AddFormat(pos, "%1d", continues);
    Ascii_SetScale(1.0f, 1.0f);
}

static void M_DrawHud(void)
{
    const GAME_MANAGER *const gm = &g_GameManager;
    g_GameManager.camera.viewport.x = 0.0f;
    g_GameManager.camera.viewport.y = 0.0f;
    g_GameManager.camera.viewport.width = 640.0f;
    g_GameManager.camera.viewport.height = 480.0f;
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    for (float y = 0.0f; y < 464.0f; y += 32.0f) {
        M_HudSprite(M_FRAME_SIDE, 0.0f, y, M_FRAME_Z, &draw);
    }
    for (float x = 416.0f; x < 624.0f; x += 32.0f) {
        for (float y = 16.0f; y < 464.0f; y += 32.0f) {
            M_HudSprite(M_FRAME_SIDE, x, y, M_FRAME_Z, &draw);
        }
    }
    for (float x = 0.0f; x < 624.0f; x += 128.0f) {
        M_HudSprite(M_FRAME_EDGE, x, 0.0f, M_FRAME_Z, &draw);
        M_HudSprite(M_FRAME_EDGE, x, 464.0f, M_FRAME_Z, &draw);
    }
    Anm_DrawUnrotated(&m_Draw.sprites[0], &draw);
    Anm_Draw(&m_Draw.sprites[1], &draw);
    for (int32_t i = 2; i <= 8; i++) {
        Anm_DrawUnrotated(&m_Draw.sprites[i], &draw);
    }
    static const float item_rows[] = { 96.0f, 112.0f, 144.0f, 160.0f, 176.0f };
    M_HudSprite(M_FRAME_EDGE, 496.0f, 48.0f, M_FRAME_Z, &draw);
    M_HudSprite(M_FRAME_EDGE, 496.0f, 64.0f, M_FRAME_Z, &draw);
    for (size_t i = 0; i < sizeof(item_rows) / sizeof(item_rows[0]); i++) {
        M_HudSprite(M_FRAME_EDGE, 496.0f, item_rows[i], M_FRAME_ITEM_Z, &draw);
    }
    M_HudSprite(M_FRAME_EDGE, 512.0f, 464.0f, M_FRAME_ITEM_Z, &draw);
    const int32_t lives = X87_Ftol(gm->player.lives);
    float x = 496.0f;
    for (int32_t i = 0; i < lives; i++, x += 16.0f) {
        M_HudSprite(M_LIFE_ICON, x, 96.0f, M_ICON_Z, &draw);
    }
    const int32_t bombs = X87_Ftol(gm->player.bombs);
    x = 496.0f;
    for (int32_t i = 0; i < bombs; i++, x += 16.0f) {
        M_HudSprite(M_BOMB_ICON, x, 112.0f, M_ICON_Z, &draw);
    }
    for (x = 32.0f; x < 368.0f; x += 128.0f) {
        M_HudSprite(M_FRAME_EDGE, x, 464.0f, M_FRAME_Z, &draw);
    }
    M_DrawScore(64.0f, gm->score.shown, gm->stats.continues_used);
    M_DrawScore(48.0f, gm->score.high, gm->score.high_continues);
    Ascii_AddFormat(
        (VEC3) { 496.0f, 160.0f, 0.0f }, "%d", gm->player.graze_total);
    Ascii_AddFormat(
        (VEC3) { 496.0f, 176.0f, 0.0f }, "%d/%d", gm->player.point_items_total,
        gm->player.next_extend_items);
    const int32_t power = X87_Ftol(gm->player.power);
    if (power > 0) {
        const float right = (float)(power + 496);
        M_Gradient(
            496.0f, 144.0f, right, 160.0f, 0.1f,
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff));
    }
    if (power < M_MAX_POWER) {
        Ascii_AddFormat((VEC3) { 496.0f, 144.0f, 0.0f }, "%d", power);
    } else {
        Ascii_AddString((VEC3) { 496.0f, 144.0f, 0.0f }, "MAX");
    }
}

static void M_DrawNoticeText(
    VEC3 pos, const char *const base, const char *const text,
    const float offset)
{
    if (Translation_HasBaseTsa()) {
        const float advance = 14.0f * g_AsciiText->scale_y;
        const float center =
            pos.x + (float)strlen(base) * advance / 2.0f + offset;
        pos.x = center - (float)strlen(text) * advance / 2.0f;
    }
    Ascii_AddString(pos, text);
}

// Draws text at the narrow style of the Border notices.
static void M_DrawNarrow(
    const VEC3 pos, const char *const base, const char *const text,
    const float offset)
{
    Ascii_SetScale(1.0f, 0.9f);
    Ascii_SetGlyphWidth(11);
    Ascii_SetColor(COLOR_ARGB(0xff, 0xe0, 0xb0, 0xff));
    M_DrawNoticeText(pos, base, text, offset);
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetScale(1.0f, 1.0f);
    Ascii_SetGlyphWidth(14);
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
            g_Strings[STRING_NOTICE_FULL_POWER], 8.5f);
        Ascii_SetColor(COLOR_WHITE);
        break;
    case GUI_NOTICE_BORDER_START:
        M_DrawNarrow(
            notice->pos, "Supernatural Border!!",
            g_Strings[STRING_NOTICE_BORDER_START], -11.5f);
        break;
    case GUI_NOTICE_CHERRY_MAX:
        Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xb0, 0xff));
        M_DrawNoticeText(
            notice->pos, "CherryPoint Max!",
            g_Strings[STRING_NOTICE_CHERRY_MAX], 8.5f);
        Ascii_SetColor(COLOR_WHITE);
        break;
    case GUI_NOTICE_BORDER_BONUS: {
        char *const text =
            Str_Format(g_Strings[STRING_NOTICE_BORDER_BONUS], notice->value);
        M_DrawNarrow(notice->pos, "Border Bonus 1234567", text, -7.5f);
        Mem_Free(text);
        break;
    }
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
            g_Gui->popups.bonus.pos, "BONUS %8d", g_Gui->popups.bonus.value);
        Ascii_SetColor(COLOR_WHITE);
    }
    M_DrawNotice();
    if (g_Gui->popups.spell_bonus.shown) {
        const GUI_POPUP *const popup = &g_Gui->popups.spell_bonus;
        VEC3 pos = pos;
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
        pos.x = (384.0f - (float)strlen("Spell Card Bonus!") * 16.0f) / 2.0f
            + 32.0f;
        pos.y = 80.0f;
        M_DrawNoticeText(
            pos, "Spell Card Bonus!", g_Strings[STRING_SPELL_BONUS_NOTICE],
            17.5f);
        pos.y += 16.0f;
        char buffer[32];
        snprintf(buffer, sizeof(buffer), "+%d", popup->value);
        pos.x = (384.0f - (float)strlen(buffer) * 32.0f) / 2.0f + 32.0f;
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

CHAIN_STATUS Gui_Draw(void)
{
    Anm_SetShake(0.0f, 0.0f);
    M_DrawStageClear();
    M_DrawMsg();
    M_DrawBanners();
    M_DrawHud();
    M_DrawPopups();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    return Gui_Draw();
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

void Gui_StartStageBars(void)
{
    m_Draw.boss_bar = GUI_BOSS_BAR_HIDDEN;
    m_Draw.boss_health_shown = 0.0f;
    Anm_StartScript(&m_Draw.bomb_bar, 1);
    Anm_StartScript(&m_Draw.spell_bar, 0);
    Anm_StartScript(&m_Draw.spell_score_bar, 2);
    Anm_StartScript(&m_Draw.spell_score_digit, 3);
}

void Gui_StepHud(void)
{
    if (g_Gui->msg.script < 0) {
        M_UpdateBossBar();
    }
    Anm_StepVms(m_Draw.sprites, GUI_SPRITE_COUNT);
}

void Gui_StepBars(void)
{
    Anm_Step(&m_Draw.bomb_bar);
    Anm_Step(&m_Draw.spell_bar);
    Anm_Step(&m_Draw.spell_score_bar);
}

void Gui_ShowBombBar(void)
{
    m_Draw.bomb_bar.pending_interrupt = 1;
}

void Gui_EndBombBar(void)
{
    m_Draw.bomb_bar.pending_interrupt = 2;
}

void Gui_ShowSpellBars(void)
{
    m_Draw.spell_bar.pending_interrupt = 1;
    m_Draw.spell_score_bar.pending_interrupt = 1;
}

void Gui_EndSpellBars(void)
{
    m_Draw.spell_bar.pending_interrupt = 2;
    m_Draw.spell_score_bar.pending_interrupt = 2;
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
