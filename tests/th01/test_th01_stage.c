#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/item_pool.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"

#include "core/base/arena.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN sprites;
    FONTS_TEXT font;
    STAGE_DATA_STAGE layouts[5];
} CASE;

// Which item each image's first pixel stands for.
#define BOMB_PIXEL (32 % 15)
#define POINT_PIXEL (33 % 15)

static int32_t M_Pellets(void)
{
    int32_t moving = 0;
    for (int32_t i = 0; i < PELLETS_COUNT; i++) {
        moving += g_PelletPool->slots[i].moving;
    }
    return moving;
}

// Puts the stage's one card back, alive, in the prepared storage.
static void M_Reload(CASE *const state)
{
    const STAGE_DATA data = { .stages = state->layouts };
    StageObjects_InitPrepared(&data, 0, true, &state->sprites);
}

static void M_Init(CASE *const state, const uint8_t hp)
{
    *state = (CASE) {};
    Th01Test_ResetWorld();
    Orb_Teleport(96, 128);
    Player_MoveTo(500);
    Random_Seed(1);
    Arena_Create(&state->arena, "stage", 1024 * 1024);
    Video_Init(Arena_Allocator(&state->arena));
    state->sprites =
        (PTN) { .count = 34, .pixels = Arena_Alloc(&state->arena, 34 * 1024) };
    memset(state->sprites.pixels, PTN_TRANSPARENT, 34 * 1024);
    for (int32_t i = 0; i < 34; i++) {
        state->sprites.pixels[i * 1024] = i % 15;
    }
    state->layouts[0].cells[2][3] =
        (STAGE_DATA_CELL) { .card = true, .card_extra_hp = hp };
    StageObjects_Prepare(Arena_Allocator(&state->arena));
    M_Reload(state);
    TEXT_GLYPH digits[10] = {};
    for (int32_t i = 0; i < 10; i++) {
        digits[i].code_point = (uint32_t)('0' + i);
        digits[i].width = 8;
        digits[i].rows[0] = 0x8000;
    }
    CHECK(IS_OK(FontAssets_LoadGlyphs(
        digits, 10, Arena_Allocator(&state->arena), &state->font)));
    Hud_Init(Arena_Allocator(&state->arena));
    Hud_Load(nullptr, &state->sprites, &state->font);
    TestSession_Edit()->stage_id = 0;
    TestSession_Edit()->settings.difficulty = DIFFICULTY_NORMAL;
}

// Raises the combo by count, flipping a fresh card each time, and puts
// the card back alive.
static void M_Combo(CASE *const state, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Stage_HitTestCards();
        M_Reload(state);
    }
}

// Runs the items out of their splash and returns the first pixel of
// the one at the card, on an otherwise blank page: BOMB_PIXEL,
// POINT_PIXEL or 0.
static int32_t M_Item(CASE *const state)
{
    for (int32_t i = 0; i < 11; i++) {
        ItemPool_UpdateAndRender(&state->sprites, &state->font);
    }
    memset(g_Video->pages[0], 0, VIDEO_PAGE_SIZE);
    Video_AccessPage(0);
    ItemPool_Render(&state->sprites);
    return Th01Test_Pixel(0, 96, 128);
}

TEST(card_scores_caps_widths_and_synchronous_order)
{
    const int16_t combos[] = { 0, 1, 26, 27, 100, 181, 182, 256, 32767 };
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        for (int32_t variant = 0; variant < 9; variant++) {
            CASE state;
            M_Init(&state, 0);
            // Builds the combo of that many card hits, without the hits.
            for (int32_t hit = 0; hit < combos[variant]; hit++) {
                Score_AddCombo();
            }
            ItemPool_Init();
            Score_Set(0);
            Stage_BeginRun(0);
            TestSession_Edit()->stage_id = 19;
            TestSession_Edit()->settings.difficulty = difficulty;
            const ORB orb = *g_Orb;
            const uint32_t rng = g_Random->seed;
            Stage_HitTestCards();
            const uint32_t square = (uint32_t)(int32_t)Math16_Wrap(
                (int32_t)combos[variant] * combos[variant]);
            uint32_t expected = 400 + square * (difficulty == 3 ? 35u : 20u);
            if (expected > 25600) {
                expected = 25600;
            }
            CHECK_EQ_INT(g_Score->value, expected);
            CHECK_EQ_INT(g_Score->combo, Math16_Wrap(combos[variant] + 1));
            CHECK_EQ_INT(
                g_Score->maximum_combo,
                combos[variant] == 32767 ? 32767 : combos[variant] + 1);
            CHECK_EQ_INT(g_StageObjects->cards[0].flag, STAGE_CARD_FLIPPING);
            CHECK(memcmp(&orb, g_Orb, sizeof(ORB)) == 0);
            CHECK_EQ_INT(g_Random->seed, rng);
            CHECK_EQ_INT(M_Item(&state), POINT_PIXEL);
            Arena_Free(&state.arena);
        }
    }
}

TEST(all_postfix_drop_cycles_and_bomb_short_circuit)
{
    for (int32_t cycle = 0; cycle < 256; cycle++) {
        for (int32_t damaging = 0; damaging < 2; damaging++) {
            CASE state;
            M_Init(&state, 0);
            if (damaging) {
                Player_StartBombDamage();
            }
            Stage_BeginRun((uint8_t)cycle);
            const uint32_t rng = g_Random->seed;
            Stage_HitTestCards();
            const uint8_t next = (uint8_t)(cycle + 1);
            const bool drop = cycle % 10 == 0;
            const bool reset = drop && next >= 140;
            CHECK_EQ_INT(g_Stage->flip_cycle, reset ? 1 : next);
            CHECK_EQ_INT(g_Random->seed, rng);
            const int32_t item = !drop //
                ? 0
                : reset && !damaging //
                    ? BOMB_PIXEL
                    : POINT_PIXEL;
            CHECK_EQ_INT(M_Item(&state), item);
            Arena_Free(&state.arena);
        }
    }
    for (int32_t flag = 0; flag < 3; flag++) {
        for (uint32_t seed = 1; seed < 12; seed++) {
            CASE state;
            M_Init(&state, 0);
            // The orb flips the card (FLIPPING), or runs it out (REMOVED).
            if (flag != STAGE_CARD_ALIVE) {
                Stage_HitTestCards();
                Score_BreakCombo();
            }
            if (flag == STAGE_CARD_REMOVED) {
                for (int32_t frame = 0; frame < 30; frame++) {
                    Stage_UpdateCards(&state.sprites, &state.font);
                }
            }
            CHECK_EQ_INT(g_StageObjects->cards[0].flag, flag);
            Player_StartBombDamage();
            Orb_Teleport(500, g_Orb->top);
            Random_Seed(seed);
            RANDOM_STATE expected = { .seed = seed };
            const bool selected = RandomState_U15(&expected) % 4 != 0;
            Stage_HitTestCards();
            CHECK_EQ_INT(g_Random->seed, expected.seed);
            CHECK_EQ_INT(g_Score->combo, selected && flag == 0);
            Arena_Free(&state.arena);
        }
    }
}

TEST(card_hp_frames_revenge_and_stage_exit)
{
    for (int32_t hp = 0; hp < 4; hp++) {
        for (int32_t stage = 9; stage <= 10; stage++) {
            CASE state;
            M_Init(&state, (uint8_t)hp);
            TestSession_Edit()->settings.difficulty = DIFFICULTY_LUNATIC;
            TestSession_Edit()->stage_id = (int16_t)(stage - 1);
            const size_t used = state.arena.used;
            for (int32_t flip = 0; flip <= hp; flip++) {
                Stage_HitTestCards();
                for (int32_t frame = 0; frame < 30; frame++) {
                    Stage_UpdateCards(&state.sprites, &state.font);
                    CHECK_EQ_INT(M_Pellets(), flip + (frame >= 24));
                    CHECK_EQ_INT(
                        g_StageObjects->cards[0].flip_frame,
                        frame == 29 ? 0 : frame + 1);
                    CHECK_EQ_INT(
                        g_StageObjects->cards[0].hp,
                        hp - flip - (frame == 29 && hp > flip));
                    CHECK_EQ_INT(g_Stage->cleared, flip == hp && frame == 29);
                    CHECK_EQ_INT(g_Player->is_hit, g_Stage->cleared);
                    CHECK_EQ_INT(state.arena.used, used);
                }
            }
            Arena_Free(&state.arena);
        }
    }
}

TEST(score_popups_render_before_card_animation_and_clear_at_28)
{
    CASE state;
    M_Init(&state, 0);
    CHECK(IS_OK(Stage_ValidateScoreFont(&state.font)));
    // Combos for 100 (shift 8), 820 (8), 1080 (0), 9780 (0), 10680 (-8)
    // and the cap 25600 (-8) at stage 0, Normal.
    const int16_t combos[] = { 0, 6, 7, 22, 23, 36 };
    const uint32_t scores[] = { 100, 820, 1080, 9780, 10680, 25600 };
    for (int32_t i = 0; i < 6; i++) {
        Score_BreakCombo();
        M_Combo(&state, combos[i]);
        Stage_HitTestCards();
        const STAGE_CARD *const card = &g_StageObjects->cards[0];
        CHECK_EQ_INT(card->score, scores[i]);
        for (int32_t frame = 0; frame < 15; frame++) {
            Stage_UpdateCards(&state.sprites, &state.font);
        }
        CHECK_EQ_INT(card->flip_frame, 15);
        memset(g_Video->pages[0], 4, VIDEO_PAGE_SIZE);
        Stage_UpdateCards(&state.sprites, &state.font);
        const int32_t shift = scores[i] > 10000 ? -8 : scores[i] > 1000 ? 0 : 8;
        const int16_t x = card->left + shift;
        CHECK_EQ_INT(Th01Test_Pixel(0, x, card->top + 8), 7);
        while (card->flip_frame < 28) {
            Stage_UpdateCards(&state.sprites, &state.font);
        }
        Stage_UpdateCards(&state.sprites, &state.font);
        CHECK_EQ_INT(card->score, 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        M_Reload(&state);
    }
    Arena_Free(&state.arena);
}

TEST(card_contact_bounds_and_portal_do_not_change_orb)
{
    const int16_t deltas[] = { -24, -23, 0, 23, 24 };
    for (int32_t y = 0; y < 5; y++) {
        for (int32_t x = 0; x < 5; x++) {
            CASE state;
            M_Init(&state, 0);
            Orb_Teleport((int16_t)(96 + deltas[x]), (int16_t)(128 + deltas[y]));
            Orb_EnterPortal();
            const ORB orb = *g_Orb;
            Stage_HitTestCards();
            CHECK_EQ_INT(g_Score->combo, x > 0 && x < 4 && y > 0 && y < 4);
            CHECK(memcmp(&orb, g_Orb, sizeof(ORB)) == 0);
            Arena_Free(&state.arena);
        }
    }
}

TEST(card_animation_overwrites_the_preceding_popup)
{
    CASE state;
    M_Init(&state, 0);
    const STAGE_CARD *const card = &g_StageObjects->cards[0];
    Stage_HitTestCards();
    for (int32_t frame = 0; frame < 18; frame++) {
        Stage_UpdateCards(&state.sprites, &state.font);
    }
    CHECK_EQ_INT(card->flip_frame, 18);
    CHECK_EQ_INT(card->score, 100);
    memset(state.sprites.pixels + 20 * 1024, 3, 1024);
    Stage_UpdateCards(&state.sprites, &state.font);
    CHECK_EQ_INT(Th01Test_Pixel(0, 104, 136), 3);
    CHECK_EQ_INT(Th01Test_Pixel(1, 104, 136), 3);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    Arena_Free(&state.arena);
}
