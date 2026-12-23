#include "th06/gui/draw.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/engine_config.h"
#include "th06/gui/state.h"
#include "th06/gui/text_image.h"
#include "th06/playfield.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/strings.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

#define M_DRAW_PRIORITY 11
#define M_BOSS_HEALTH_BAR 0x15
#define M_MAX_POWER 128
#define M_FRAME_Z 0.49f
#define M_FRAME_SIDE 6
#define M_FRAME_TOP 7
#define M_FRAME_BOTTOM 8
#define M_FULL_POWER_SPRITE 0x12
#define M_VALUE_BACKGROUND 0x16
#define M_SET_SPRITE_OPCODE 1
#define M_FRONT_SCRIPT 0x600
#define M_BOSS_BAR_APPEAR_SCRIPT 0x613
#define M_BOSS_BAR_LEAVE_SCRIPT 0x614
#define M_BOMB_BAR_SCRIPT 0x617
#define M_SPELL_BAR_SCRIPT 0x618
#define M_BOSS_BAR_ALPHA_STEP 4
#define M_BOSS_BAR_ALPHA_RISE_END 0xfc
#define M_BOSS_BAR_ALPHA_MAX 0xff
#define M_BOSS_HEALTH_RISE 0.01f
#define M_BOSS_HEALTH_FALL 0.02f

static CHAIN_ELEM m_Elem;
static GUI_DRAW m_Draw;
const GUI_DRAW *const g_GuiDraw = &m_Draw;

static const uint32_t m_TimerColors[] = {
    COLOR_ARGB(0x00, 0xa0, 0xd0, 0xff),
    COLOR_ARGB(0x00, 0xa0, 0x80, 0xff),
    COLOR_ARGB(0x00, 0xe0, 0x80, 0xc0),
    COLOR_ARGB(0x00, 0xff, 0x40, 0x40),
};

static const int32_t m_HudLabels[] = { 5, 0, 1, 3, 4, 2 };
// The rows of the GUI_HUD_VALUE values.
static const float m_ValueRows[] = { 122, 146, 186, 206, 226 };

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

// Ids of the gradient quads, so that they blend between ticks. ANM
// sprites take ids from 1 << 32 up.
enum {
    M_BOX_ID = 1,
    M_POWER_ID,
};

static void M_Gradient(
    const float x0, const float y0, const float x1, const float y1,
    const float depth, const uint32_t left_top, const uint32_t right_top,
    const uint32_t left_bottom, const uint32_t right_bottom, const uint64_t id)
{
    const GFX_VERTEX vertices[4] = {
        { { x0, y0, depth }, M_DrawColor(left_top), {} },
        { { x1, y0, depth }, M_DrawColor(right_top), {} },
        { { x1, y1, depth }, M_DrawColor(right_bottom), {} },
        { { x0, y1, depth }, M_DrawColor(left_bottom), {} },
    };
    GFX_VIEW view = GfxView_GetScreen();
    view = GfxView_OffsetPixels(&view, 0.5f, 0.5f);
    view.id = ANM_VIEW_SCREEN;
    Gfx_SetView(&view);
    Gfx_DrawQuad(
        &(GFX_STATE) { .blend = GFX_BLEND_ALPHA, .alpha_ref = ANM_ALPHA_REF },
        nullptr, vertices, id);
}

// Returns the width of a dialogue line: the width of the sprite that the
// script of the first line shows first, which is 256 in the original.
static float M_LineWidth(void)
{
    const ANM_SCRIPT *const script = Anm_GetScript(GUI_LINE_SCRIPT);
    for (int32_t i = 0; script != nullptr && i < script->count; i++) {
        if (script->instrs[i].opcode == M_SET_SPRITE_OPCODE) {
            ANM_VM vm;
            Anm_ClearVm(&vm);
            Anm_SetSprite(
                &vm,
                (int32_t)script->instrs[i].args[0] + script->sprite_offset);
            if (vm.sprite_data != nullptr) {
                return vm.sprite_data->width;
            }
            break;
        }
    }
    return 256.0f;
}

static void M_DrawMsg(void)
{
    if (g_Gui->msg.script < 0
        || (g_Session->run.stage == STAGE_6
            && (g_Gui->msg.script == 1 || g_Gui->msg.script == 11))) {
        return;
    }
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    Anm_DrawUnrotated(&g_Gui->msg.portraits[0], &draw);
    Anm_DrawUnrotated(&g_Gui->msg.portraits[1], &draw);
    const float height = g_Gui->msg.timer.current < 60
        ? (float)g_Gui->msg.timer.current * 48.0f / 60.0f
        : 48.0f;
    const float width = M_LineWidth();
    const float center =
        (g_Playfield->area.width - width) / 2.0f + g_Playfield->area.x;
    M_Gradient(
        center - 16.0f, 384.0f, center + width + 16.0f, 384.0f + height, 0.0f,
        COLOR_ARGB(0xd0, 0x00, 0x00, 0x00), COLOR_ARGB(0xd0, 0x00, 0x00, 0x00),
        COLOR_ARGB(0x90, 0x00, 0x00, 0x00), COLOR_ARGB(0x90, 0x00, 0x00, 0x00),
        M_BOX_ID);
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(&g_Gui->msg.lines[i], &draw);
    }
    const bool reversed = g_EngineConfig->gui_layout.nameplates_reversed;
    for (int32_t i = 0; i < MSG_LINE_COUNT; i++) {
        Anm_DrawUnrotated(
            &g_Gui->msg.nameplates[reversed ? MSG_LINE_COUNT - 1 - i : i],
            &draw);
    }
}

// Draws a bomb or spell card name and its bar with the "gui_layout" key
// banner_crop. The name row is cropped to the bar width less 16 pixels from
// its left edge. The crop moves by the texture width less half the crop
// width: to the right for a spell card name, and to the left for a bomb
// name. The bar ends at the right edge of the crop.
static void M_DrawCroppedBanner(
    ANM_VM *const bar, const ANM_VM *const name, const float bar_width,
    const bool spell, const ANM_DRAW *const draw)
{
    if (!name->shown || name->sprite_data == nullptr) {
        return;
    }
    const float width = bar_width - 16.0f;
    ANM_SPRITE sprite = *name->sprite_data;
    sprite.x1 = sprite.x0 + width;
    sprite.width = width;
    sprite.u1 = sprite.x1 / sprite.texture_width;
    ANM_VM cropped = *name;
    cropped.sprite_data = &sprite;
    const float shift = sprite.texture_width - width * 0.5f;
    cropped.pos.x = spell ? shift + name->pos.x : name->pos.x - shift;
    bar->pos = cropped.pos;
    bar->pos.x = (width - bar_width) * 0.5f + cropped.pos.x;
    bar->scale_x = bar_width / 14.0f;
    Anm_DrawUnrotated(bar, draw);
    Anm_DrawUnrotated(&cropped, draw);
}

static void M_DrawStageLabel(VEC3 pos, const char *const format)
{
    char *const text = Str_Format(format, g_Session->run.stage);
    if (g_EngineConfig->gui_layout.center_stage_label) {
        pos.x =
            224.0f - (float)strlen(text) * 14.0f * g_AsciiText->scale_x / 2.0f;
    }
    Ascii_AddString(pos, text);
    Mem_Free(text);
}

static void M_DrawBanners(void)
{
    ANM_DRAW world = Playfield_GetDraw();
    world.interpolate = true;
    world.depth_test = GFX_DEPTH_ALWAYS;
    ANM_DRAW screen = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    screen.interpolate = true;
    if (g_Gui->banners.stage_name.shown) {
        VEC3 pos = { 168.0f, 198.0f, 0.0f };
        Ascii_SetColor(
            (g_Gui->banners.stage_name.color & 0xff000000u) | 0xffff40u);
        if (!g_Session->run.in_demo) {
            Anm_Draw3DRounded(&g_Gui->banners.stage_name, &world);
            const bool logo = Gui_ShowsStageLogo();
            if (!logo && g_Session->run.stage < STAGE_6) {
                M_DrawStageLabel(pos, g_Strings[STRING_STAGE_LABEL]);
            } else if (!logo) {
                pos.x = 136.0f;
                const STRING label = g_Session->run.stage == STAGE_6
                    ? STRING_STAGE_LABEL_FINAL
                    : STRING_STAGE_LABEL_EXTRA;
                M_DrawStageLabel(pos, g_Strings[label]);
            }
        } else {
            pos.x = 136.0f;
            M_DrawStageLabel(pos, g_Strings[STRING_STAGE_LABEL_DEMO]);
        }
        Ascii_SetColor(COLOR_WHITE);
    }
    if (g_Gui->banners.song_name.shown && !g_Session->run.in_demo) {
        Anm_Draw3DRounded(&g_Gui->banners.song_name, &world);
    }
    Anm_DrawUnrotated(&g_Gui->banners.bomb_portrait, &screen);
    Anm_DrawUnrotated(&g_Gui->banners.spell_portrait, &screen);
    if (g_EngineConfig->gui_layout.banner_crop) {
        M_DrawCroppedBanner(
            &m_Draw.bomb_bar, &g_Gui->banners.bomb_name,
            g_Gui->banners.bomb_width, false, &screen);
        M_DrawCroppedBanner(
            &m_Draw.spell_bar, &g_Gui->banners.spell_name,
            g_Gui->banners.spell_width, true, &screen);
    } else if (g_Gui->banners.bomb_name.shown) {
        m_Draw.bomb_bar.pos = g_Gui->banners.bomb_name.pos;
        m_Draw.bomb_bar.pos.x +=
            g_Gui->banners.bomb_width * 16.0f / 15.0f / 2.0f + -128.0f - 16.0f;
        m_Draw.bomb_bar.scale_x = g_Gui->banners.bomb_width / 14.0f;
        Anm_DrawUnrotated(&m_Draw.bomb_bar, &screen);
        Anm_DrawUnrotated(&g_Gui->banners.bomb_name, &screen);
    }
    if (!g_EngineConfig->gui_layout.banner_crop
        && g_Gui->banners.spell_name.shown) {
        m_Draw.spell_bar.pos = g_Gui->banners.spell_name.pos;
        m_Draw.spell_bar.pos.x +=
            128.0f - g_Gui->banners.spell_width * 16.0f / 15.0f / 2.0f;
        m_Draw.spell_bar.scale_x = g_Gui->banners.spell_width / 14.0f;
        Anm_DrawUnrotated(&m_Draw.spell_bar, &screen);
        Anm_DrawUnrotated(&g_Gui->banners.spell_name, &screen);
    }
    if (g_Gui->loading.sprite >= 0) {
        Anm_DrawUnrotated(&g_Gui->loading, &screen);
    }
}

static void M_HudSprite(const int32_t index, const float x, const float y)
{
    const ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    ANM_VM *const vm = &m_Draw.sprites[index];
    vm->pos = (VEC3) { x, y, M_FRAME_Z };
    Anm_DrawUnrotated(vm, &draw);
}

// Starts a redraw of each value that changed since it was last drawn.
// An extend redraws the lives even when they stay at 8.
static void M_MarkChangedValues(void)
{
    const int32_t values[GUI_HUD_VALUE_COUNT] = {
        [GUI_HUD_LIVES] = g_Session->player.lives,
        [GUI_HUD_BOMBS] = g_Session->player.bombs,
        [GUI_HUD_POWER] = g_Session->player.power,
        [GUI_HUD_GRAZE] = g_Session->player.graze,
        [GUI_HUD_POINTS] = g_Session->player.point_items,
    };
    for (int32_t i = 0; i < GUI_HUD_VALUE_COUNT; i++) {
        if (values[i] != m_Draw.values_drawn[i]) {
            Gui_RedrawHudValue((GUI_HUD_VALUE)i);
        }
        m_Draw.values_drawn[i] = values[i];
    }
    const int8_t extend = g_Session->score.next_extend;
    if (extend > m_Draw.extend_drawn) {
        Gui_RedrawHudValue(GUI_HUD_LIVES);
    }
    m_Draw.extend_drawn = extend;
}

static void M_DrawHudFrame(void)
{
    ANM_VM *const sprites = m_Draw.sprites;
    const ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    for (float y = 0.0f; y < 464.0f; y += 32.0f) {
        M_HudSprite(M_FRAME_SIDE, 0.0f, y);
    }
    for (float x = 416.0f; x < 624.0f; x += 32.0f) {
        for (float y = 0.0f; y < 464.0f; y += 32.0f) {
            M_HudSprite(M_FRAME_SIDE, x, y);
        }
    }
    for (float x = 32.0f; x < 416.0f; x += 32.0f) {
        M_HudSprite(M_FRAME_TOP, x, 0.0f);
    }
    for (float x = 32.0f; x < 416.0f; x += 32.0f) {
        M_HudSprite(M_FRAME_BOTTOM, x, 464.0f);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_HudLabels); i++) {
        Anm_Draw(&sprites[m_HudLabels[i]], &draw);
    }
    for (int32_t i = 9; i <= 15; i++) {
        Anm_DrawUnrotated(&sprites[i], &draw);
    }
}

// Draws the lives, bombs and power that are due a redraw.
static void M_DrawHudValues(void)
{
    ANM_VM *const sprites = m_Draw.sprites;
    const ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_HUD);
    const int32_t *const frames = m_Draw.value_frames;
    const int32_t lives =
        frames[GUI_HUD_LIVES] > 0 ? g_Session->player.lives : 0;
    const int32_t bombs =
        frames[GUI_HUD_BOMBS] > 0 ? g_Session->player.bombs : 0;
    for (int32_t i = 0; i < lives; i++) {
        M_HudSprite(0x10, 496.0f + (float)i * 16.0f, 122.0f);
    }
    for (int32_t i = 0; i < bombs; i++) {
        M_HudSprite(0x11, 496.0f + (float)i * 16.0f, 146.0f);
    }
    if (frames[GUI_HUD_POWER] == 0) {
        return;
    }
    if (g_Session->player.power > 0) {
        M_Gradient(
            496, 186, (float)g_Session->player.power + 496.0f, 202, 0.1f,
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0xe0, 0xe0, 0xe0, 0xff),
            COLOR_ARGB(0x80, 0xe0, 0xe0, 0xff), M_POWER_ID);
        if (g_Session->player.power >= M_MAX_POWER) {
            sprites[M_FULL_POWER_SPRITE].pos = (VEC3) { 496, 186, 0 };
            Anm_DrawUnrotated(&sprites[M_FULL_POWER_SPRITE], &draw);
        }
    }
    if (g_Session->player.power < M_MAX_POWER) {
        Ascii_AddFormat((VEC3) { 496, 186, 0 }, "%d", g_Session->player.power);
    }
}

static void M_DrawHud(void)
{
    ANM_VM *const sprites = m_Draw.sprites;
    ANM_DRAW draw = M_ScreenDraw(ANM_VIEW_PLAY_AREA);
    // The enemy label slides in and the health bar shrinks: both blend.
    draw.interpolate = true;
    if (g_Gui->msg.script < 0
        && (int32_t)g_Gui->boss.present + (int32_t)m_Draw.boss_bar > 0) {
        Anm_DrawUnrotated(&sprites[GUI_HUD_BOSS_BAR], &draw);
        ANM_VM *const health = &sprites[M_BOSS_HEALTH_BAR];
        health->anchor = 3;
        health->scale_x = m_Draw.boss_health_shown * 288.0f / 14.0f;
        health->pos = (VEC3) { 96.0f, 24.0f, 0.0f };
        Anm_DrawUnrotated(health, &draw);
        Ascii_SetColor((m_Draw.boss_bar_alpha << 24) | 0xffff80u);
        Ascii_AddFormat((VEC3) { 80, 16, 0 }, "%d", g_Gui->boss.lives);
        const int32_t level = g_Gui->boss.seconds >= 20 //
            ? 0
            : g_Gui->boss.seconds >= 10 //
                ? 1
                : g_Gui->boss.seconds >= 5 //
                    ? 2
                    : 3;
        const uint32_t color = m_TimerColors[level];
        Ascii_SetColor((m_Draw.boss_bar_alpha << 24) | color);
        const int32_t seconds =
            g_Gui->boss.seconds > 99 ? 99 : g_Gui->boss.seconds;
        if (seconds < 10 && m_Draw.boss_seconds_drawn != g_Gui->boss.seconds) {
            Sound_PlayEffect(SOUND_EFFECT_TIMEOUT);
        }
        Ascii_AddFormat((VEC3) { 384, 16, 0 }, "%.2d", seconds);
        Ascii_SetColor(COLOR_WHITE);
        m_Draw.boss_seconds_drawn = g_Gui->boss.seconds;
    }
    Playfield_SetViewport(true);
    M_MarkChangedValues();
    // The frame also draws while its script runs.
    const ANM_VM *const frame = &sprites[M_FRAME_SIDE];
    const bool scripted = frame->script != nullptr && frame->pc >= 0;
    if (scripted || m_Draw.frame_frames > 0) {
        M_DrawHudFrame();
        for (int32_t i = 0; i < GUI_HUD_VALUE_COUNT; i++) {
            Gui_RedrawHudValue((GUI_HUD_VALUE)i);
        }
    }
    M_HudSprite(M_VALUE_BACKGROUND, 496, 58);
    M_HudSprite(M_VALUE_BACKGROUND, 496, 82);
    for (int32_t i = 0; i < GUI_HUD_VALUE_COUNT; i++) {
        if (m_Draw.value_frames[i] > 0) {
            M_HudSprite(M_VALUE_BACKGROUND, 496, m_ValueRows[i]);
        }
    }
    M_HudSprite(M_VALUE_BACKGROUND, 488, 464);
    M_HudSprite(M_VALUE_BACKGROUND, 0, 464);
    M_DrawHudValues();
    Ascii_AddFormat((VEC3) { 496, 82, 0 }, "%.9u", g_Session->score.shown);
    Ascii_AddFormat((VEC3) { 496, 58, 0 }, "%.9u", g_Session->score.high);
    if (m_Draw.value_frames[GUI_HUD_GRAZE] > 0) {
        const VEC3 pos = { 496, 206, 0 };
        Ascii_AddFormat(pos, "%d", g_Session->player.graze);
    }
    if (m_Draw.value_frames[GUI_HUD_POINTS] > 0) {
        const VEC3 pos = { 496, 226, 0 };
        Ascii_AddFormat(pos, "%d", g_Session->player.point_items);
    }
    for (int32_t i = 0; i < GUI_HUD_VALUE_COUNT; i++) {
        if (m_Draw.value_frames[i] > 0) {
            m_Draw.value_frames[i]--;
        }
    }
}

static void M_DrawPopups(void)
{
    Ascii_SetInArena(true);
    if (g_Gui->popups.bonus.shown) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0xff, 0x80));
        char *const text = Str_Format(
            g_Strings[STRING_ASCII_BONUS_FORMAT], g_Gui->popups.bonus.value);
        VEC3 pos = g_Gui->popups.bonus.pos;
        if (g_EngineConfig->gui_layout.right_align_bonus_popup) {
            pos.x += 120.0f - (float)strlen(text) * 7.0f * g_AsciiText->scale_x;
        }
        Ascii_AddString(pos, text);
        Mem_Free(text);
        Ascii_SetColor(COLOR_WHITE);
    }
    if (g_Gui->popups.full_power.shown) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xc0, 0xb0, 0xff));
        Ascii_AddString(g_Gui->popups.full_power.pos, "Full Power Mode!!");
        Ascii_SetColor(COLOR_WHITE);
    }
    if (g_Gui->popups.spell_bonus.shown) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x00, 0x00));
        VEC3 pos = g_Gui->popups.spell_bonus.pos;
        pos.x = (384.0f - (float)strlen("Spell Card Bonus!") * 16.0f) / 2.0f
            + 32.0f;
        pos.y = 80.0f;
        VEC3 label_pos = pos;
        const char *const label = g_Strings[STRING_SPELL_BONUS_NOTICE];
        if (g_EngineConfig->gui_layout.center_spell_bonus_label) {
            label_pos.x =
                224.0f - (float)strlen(label) * 7.0f * g_AsciiText->scale_x;
        }
        Ascii_AddString(label_pos, label);
        char buffer[32];
        snprintf(
            buffer, sizeof(buffer), "+%d", g_Gui->popups.spell_bonus.value);
        Ascii_SetScale(2.0f, 2.0f);
        Ascii_SetColor(COLOR_ARGB(0xff, 0xff, 0x80, 0x80));
        pos.x = (384.0f - (float)strlen(buffer) * 32.0f) / 2.0f + 32.0f;
        pos.y += 16.0f;
        Ascii_AddString(pos, buffer);
        Ascii_SetScale(1.0f, 1.0f);
        Ascii_SetColor(COLOR_WHITE);
    }
    Ascii_SetInArena(false);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    M_DrawMsg();
    M_DrawBanners();
    M_DrawHud();
    M_DrawPopups();
    if (m_Draw.frame_frames > 0) {
        m_Draw.frame_frames--;
    }
    return CHAIN_CONTINUE;
}

static void M_UpdateBossBar(void)
{
    ANM_VM *const bar = &m_Draw.sprites[GUI_HUD_BOSS_BAR];
    if (g_Gui->boss.present) {
        if (m_Draw.boss_bar == GUI_BOSS_BAR_HIDDEN) {
            Anm_StartScript(bar, M_BOSS_BAR_APPEAR_SCRIPT);
            m_Draw.boss_bar = GUI_BOSS_BAR_APPEARING;
            m_Draw.boss_bar_alpha = 0;
        } else {
            // A bar that leaves when a boss comes back counts as shown
            // once its leaving script ends.
            if (Anm_Step(bar)) {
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
            Anm_StartScript(bar, M_BOSS_BAR_LEAVE_SCRIPT);
            m_Draw.boss_bar = GUI_BOSS_BAR_LEAVING;
        }
        // From 0xff, the alpha passes 3 and wraps below 0.
        if (m_Draw.boss_bar_alpha > 0) {
            m_Draw.boss_bar_alpha -= M_BOSS_BAR_ALPHA_STEP;
        } else {
            m_Draw.boss_bar_alpha = 0;
        }
        if (Anm_Step(bar)) {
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

void Gui_RedrawHud(void)
{
    m_Draw.frame_frames = 3;
}

void Gui_RedrawHudValue(const GUI_HUD_VALUE value)
{
    m_Draw.value_frames[value] = 2;
}

void Gui_StartStageBars(void)
{
    m_Draw.boss_bar = GUI_BOSS_BAR_HIDDEN;
    m_Draw.boss_health_shown = 0.0f;
    Anm_StartScript(&m_Draw.bomb_bar, M_BOMB_BAR_SCRIPT);
    Anm_StartScript(&m_Draw.spell_bar, M_SPELL_BAR_SCRIPT);
}

void Gui_StepHud(void)
{
    for (int32_t i = 0; i < GUI_SPRITE_COUNT; i++) {
        if (i == GUI_HUD_BOSS_BAR && g_Gui->msg.script < 0) {
            M_UpdateBossBar();
        } else {
            Anm_Step(&m_Draw.sprites[i]);
        }
    }
}
