#include "th09/gui/draw.h"

#include "th09/anm.h"
#include "th09/ascii.h"
#include "th09/gui/msg.h"
#include "th09/gui/state.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/assert.h"
#include "core/gfx/draw.h"
#include "stg/chain.h"

#define M_DRAW_PRIORITY 0x1c
#define M_SIDE_DRAW_PRIORITY 0x1a
#define M_BOX_TOP 364.0f
#define M_BOX_LEFT 64.0f
#define M_BOX_RIGHT 576.0f
#define M_BOX_HEIGHT 60.0f
#define M_BOX_GROW_FRAMES 40

static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_SideDrawElems[SIDE_SHARED];
// Holds the blend that the text box draws with: none.
static const ANM_VM m_Box;

// Orders the portraits that are not mirrored, back to front, while P1 or
// P2 speaks, story face 2 speaks, or story face 3 does.
static const int32_t m_PortraitOrders[3][6] = {
    { 6, 7, 4, 5, 0, 1 },
    { 6, 7, 0, 1, 4, 5 },
    { 4, 5, 0, 1, 6, 7 },
};

// Draws a copy of vm at the screen position of its pos_offset in side's
// play area, plus origin, which the original writes into vm itself.
static void M_DrawPlaced(
    const ANM_VM *const vm, const SIDE_ID side, const VEC3 origin,
    const ANM_DRAW *const draw, const bool rotated)
{
    ANM_VM placed = *vm;
    const VEC3 at = {
        origin.x + vm->pos_offset.x,
        origin.y + vm->pos_offset.y,
        0.0f,
    };
    placed.pos = Playfield_ToScreen(side, at);
    placed.pos.z = 0.0f;
    if (rotated) {
        Anm_Draw(&placed, draw);
    } else {
        Anm_DrawUnrotated(&placed, draw);
    }
}

static void M_DrawAll(
    const ANM_VM *const vms, const int32_t count, const SIDE_ID side,
    const VEC3 origin, const ANM_DRAW *const draw, const bool rotated)
{
    for (int32_t i = 0; i < count; i++) {
        M_DrawPlaced(&vms[i], side, origin, draw, rotated);
    }
}

static void M_DrawPortraits(const ANM_DRAW *const draw)
{
    const ANM_VM *const portraits = g_GuiMsg->portraits;
    const int32_t speaker = g_GuiMsg->speaker;
    const int32_t *const order =
        m_PortraitOrders[speaker < 2 ? 0 : speaker - 1];
    for (int32_t i = 0; i < 6; i++) {
        Anm_DrawUnrotated(&portraits[order[i]], draw);
    }
    Anm_DrawUnrotatedMirrored(&portraits[2], draw);
    Anm_DrawUnrotatedMirrored(&portraits[3], draw);
}

static void M_DrawBox(const ANM_DRAW *const draw)
{
    const int32_t frames = g_GuiMsg->box_frames;
    const float height =
        frames < M_BOX_GROW_FRAMES ? (float)frames * 1.5f : M_BOX_HEIGHT;
    if (height <= 0.0f || !g_GuiMsg->text_box_shown) {
        return;
    }
    const ANM_FAN_VERTEX vertices[4] = {
        { { M_BOX_LEFT, M_BOX_TOP, 0.0f }, 0xd0000000 },
        { { M_BOX_RIGHT, M_BOX_TOP, 0.0f }, 0xd0000000 },
        { { M_BOX_LEFT, M_BOX_TOP + height, 0.0f }, 0x90000000 },
        { { M_BOX_RIGHT, M_BOX_TOP + height, 0.0f }, 0x90000000 },
    };
    Anm_DrawColoredStrip(&m_Box, vertices, 4, draw);
}

static void M_DrawMsg(const ANM_DRAW *const draw)
{
    if (!Gui_IsMsgRunning()) {
        return;
    }
    M_DrawPortraits(draw);
    M_DrawBox(draw);
    Anm_DrawUnrotated(&g_GuiMsg->lines[0], draw);
    Anm_DrawUnrotated(&g_GuiMsg->lines[1], draw);
    Anm_DrawUnrotated(&g_GuiMsg->nameplate, draw);
}

static void M_DrawBonus(VEC3 pos)
{
    Ascii_AddFormat(pos, "%7d", g_Gui->round.bonus.lives);
    pos.y += 16.0f;
    Ascii_AddFormat(pos, "%7d", g_Gui->round.bonus.max_combo);
    pos.y += 16.0f;
    Ascii_AddFormat(pos, "%7d", g_Gui->round.bonus.level_1_attacks);
    pos.y += 16.0f;
    Ascii_AddFormat(pos, "%7d", g_Gui->round.bonus.level_2_attacks);
    pos.y += 16.0f;
    Ascii_AddFormat(pos, "%7d", g_Gui->round.bonus.level_3_attacks);
    pos.y += 16.0f;
    pos.x -= 9.0f;
    if (g_Session->story.round == 8
        && g_Session->run.mode != SESSION_MODE_MATCH) {
        Ascii_AddFormat(pos, "%8d", g_Gui->round.bonus.story_lives);
    }
    pos.y += 32.0f;
    Ascii_AddFormat(pos, "%8d", g_Gui->round.bonus.total);
}

static void M_DrawRound(const ANM_DRAW *const draw)
{
    const ANM_VM *const sprites = g_Gui->round.sprites;
    const VEC3 origin = {};
    const bool scored = g_Gui->round.state == GUI_ROUND_SCORED;
    // The side sprites blend in their play areas' draws; this one too.
    ANM_DRAW shared = *draw;
    shared.interpolate = true;
    Anm_DrawUnrotated(&sprites[0], &shared);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        const ANM_DRAW side_draw = Playfield_GetDraw(side);
        M_DrawPlaced(&sprites[1 + side], side, origin, &side_draw, false);
        if (!scored || g_Gui->round.winner != side) {
            continue;
        }
        M_DrawPlaced(&sprites[3], side, origin, &side_draw, false);
        if (side == SIDE_P1) {
            M_DrawPlaced(&sprites[4], side, origin, &side_draw, false);
            M_DrawPlaced(&sprites[5], side, origin, &side_draw, false);
        }
        M_DrawPlaced(&sprites[6], side, origin, &side_draw, false);
    }
    if (scored && g_Gui->round.frames > 20) {
        const float x = g_Gui->round.winner == SIDE_P1 ? 224.0f : 544.0f;
        M_DrawBonus((VEC3) { x, 226.0f, 0.0f });
    }
}

static void M_DrawClock(void)
{
    const uint32_t frames = g_Session->rank.clock_frames;
    const uint32_t minutes = frames / 3600;
    const uint32_t seconds = frames / 60 % 60;
    if (g_Session->run.mode == SESSION_MODE_MATCH) {
        Ascii_AddFormat(
            (VEC3) { 297.0f, 0.0f, 0.0f }, "%.2u:%.2u", minutes, seconds);
        return;
    }
    Ascii_AddFormat(
        (VEC3) { 260.0f, 0.0f, 0.0f }, "STAGE %d %.2u:%.2u",
        (int)g_Session->story.round + 1, minutes, seconds);
}

// The corners of each play area's outline, as a closed strip.
static const VEC2 m_OutlineCorners[2][5] = {
    // clang-format off
    { { 15.0f, 15.0f }, { 15.0f, 464.0f }, { 304.0f, 464.0f },
      { 304.0f, 15.0f }, { 15.0f, 15.0f } },
    { { 335.0f, 15.0f }, { 335.0f, 464.0f }, { 624.0f, 464.0f },
      { 624.0f, 15.0f }, { 335.0f, 15.0f } },
    // clang-format on
};

static void M_DrawOutlines(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < 2; i++) {
        ANM_FAN_VERTEX vertices[5];
        for (int32_t j = 0; j < 5; j++) {
            const VEC2 corner = m_OutlineCorners[i][j];
            vertices[j] = (ANM_FAN_VERTEX) {
                { corner.x, corner.y, 0.0f },
                g_Gui->outlines[i].shown,
            };
        }
        Anm_DrawColoredLineStrip(nullptr, vertices, 5, draw);
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const ANM_DRAW draw = Anm_GetScreenDraw();
    for (int32_t i = 0; i < GUI_FRAME_SPRITE_COUNT; i++) {
        Anm_DrawUnrotated(&g_Gui->frame[i], &draw);
    }
    // The markers follow the bosses and the portraits slide: both blend.
    ANM_DRAW moving = draw;
    moving.interpolate = true;
    Anm_DrawUnrotated(&g_Gui->enemy_markers[0], &moving);
    Anm_DrawUnrotated(&g_Gui->enemy_markers[1], &moving);
    M_DrawOutlines(&draw);
    M_DrawMsg(&moving);
    if (g_Gui->round.state != GUI_ROUND_PLAYING) {
        M_DrawRound(&draw);
    }
    M_DrawClock();
    Anm_DrawUnrotated(&g_Gui->song_title, &draw);
    Anm_DrawUnrotated(&g_Gui->story_labels[0], &draw);
    Anm_DrawUnrotated(&g_Gui->story_labels[1], &draw);
    return CHAIN_CONTINUE;
}

RESULT Gui_RegisterDraw(void)
{
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Gui_RemoveDraw(void)
{
    Chain_Remove(&m_DrawElem);
}

static void M_DrawWipe(
    const GUI_SIDE *const gui, const SIDE_ID side, const ANM_DRAW *const draw)
{
    if (gui->wipe == GUI_WIPE_NONE) {
        return;
    }
    const float frames = Timer_GetFloat(&gui->wipe_timer);
    const float capped = frames < 30.0f ? frames : 30.0f;
    const bool closing = gui->wipe == GUI_WIPE_IN;
    const float left = closing ? -144.0f : 144.0f;
    const float right = -left;
    const float bottom = closing ? 448.0f : 0.0f;
    const float top = 448.0f - bottom;
    const VEC2 triangles[4][3] = {
        {
            { left, 0.0f },
            { right, 0.0f },
            { left, capped * (448.0f / 30.0f) },
        },
        {
            { left, 448.0f },
            { right, 448.0f },
            { right, 448.0f - frames * (448.0f / 30.0f) },
        },
        {
            { -144.0f, top },
            { -144.0f, bottom },
            { frames * (288.0f / 30.0f) - 144.0f, bottom },
        },
        {
            { 144.0f, bottom },
            { 144.0f, top },
            { 144.0f - frames * (288.0f / 30.0f), top },
        },
    };
    const GFX_STATE state = { .depth_test = draw->depth_test };
    Gfx_SetView(&draw->view);
    for (int32_t i = 0; i < 4; i++) {
        GFX_VERTEX quad[4];
        for (int32_t j = 0; j < 3; j++) {
            VEC3 pos = Playfield_ToScreen(
                side, (VEC3) { triangles[i][j].x, triangles[i][j].y, 0.0f });
            quad[j] = (GFX_VERTEX) {
                .position = pos,
                .color = { .alpha = 255 },
            };
        }
        // Repeating the last vertex makes the quad's second triangle empty.
        quad[3] = quad[2];
        Gfx_DrawQuad(&state, nullptr, quad, 0);
    }
}

static CHAIN_STATUS M_DrawSide(void *const arg)
{
    const GUI_SIDE *const gui = arg;
    const SIDE_ID side = (SIDE_ID)(gui - g_GuiSides);
    // Stops the side's shake: the sprites drawn after the gauges hold still.
    Playfield_SetShake(side, (VEC2) {});
    const ANM_DRAW draw = Playfield_GetDraw(side);
    const VEC3 none = {};
    const VEC3 player = g_Players[side].pos;
    M_DrawAll(gui->combo, GUI_COMBO_SPRITE_COUNT, side, none, &draw, true);
    M_DrawAll(gui->lives, GUI_LIFE_SPRITE_COUNT, side, none, &draw, true);
    M_DrawAll(gui->gauges, GUI_GAUGE_SPRITE_COUNT, side, none, &draw, true);
    M_DrawAll(gui->attack_faces, 2, side, none, &draw, false);
    M_DrawPlaced(&gui->combo_timer, side, none, &draw, false);
    M_DrawAll(gui->score, GUI_SCORE_SPRITE_COUNT, side, none, &draw, false);
    M_DrawPlaced(&gui->round_sign, side, none, &draw, false);
    M_DrawAll(gui->charge, GUI_CHARGE_SPRITE_COUNT, side, player, &draw, false);
    VEC3 level = player;
    if (gui->charge_shown) {
        level.y -= 24.0f;
    }
    M_DrawAll(gui->level, GUI_LEVEL_SPRITE_COUNT, side, level, &draw, false);
    M_DrawAll(
        gui->cpu_timer, GUI_CPU_TIMER_SPRITE_COUNT, side, player, &draw, false);
    M_DrawAll(gui->alarm, 2, side, player, &draw, false);
    M_DrawPlaced(&gui->cpu_ready, side, player, &draw, false);
    M_DrawAll(
        gui->story_lives, GUI_STORY_LIFE_SPRITE_COUNT, side, none, &draw,
        false);
    M_DrawAll(gui->wins, GUI_WIN_SPRITE_COUNT, side, none, &draw, true);
    M_DrawWipe(gui, side, &draw);
    return CHAIN_CONTINUE;
}

RESULT Gui_RegisterSideDraw(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    CHAIN_ELEM *const elem = &m_SideDrawElems[side];
    Chain_InitElem(elem, M_DrawSide, (void *)&g_GuiSides[side]);
    return Chain_AddDraw(elem, (int16_t)(M_SIDE_DRAW_PRIORITY + side));
}

void Gui_RemoveSideDraw(const SIDE_ID side)
{
    Chain_Remove(&m_SideDrawElems[side]);
}
