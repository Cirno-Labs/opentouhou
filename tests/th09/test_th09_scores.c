#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/ascii.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/sound.h"

#include "core/gfx.h"
#include "stg/chain.h"

#include <string.h>

// Brings the title from its first calc to its menu.
#define M_OPEN_FRAMES 18
// Counts the downs from the title menu's first entry to Result, past the
// locked Extra entry.
#define M_RESULT_DOWNS 3
#define M_NAMES 0x3c

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        MenuSetup_Press(input);
    }
}

// Opens the tables from the title and waits out their first eight calcs.
static void M_OpenScores(void)
{
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    M_PressTimes(m_Down, M_RESULT_DOWNS);
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_SCORES));
    CHECK_EQ_INT(g_Menu->help, -1);
    MenuSetup_Run(8);
}

// Returns the character whose name shows as chosen.
static int32_t M_Chosen(void)
{
    int32_t chosen = -1;
    for (int32_t i = 0; i < SCORE_CHARACTER_COUNT; i++) {
        const ANM_VM *const vm = &g_Menu->sprites[M_NAMES + i * 2];
        if (vm->sprite == vm->base_sprite) {
            CHECK_EQ_INT(chosen, -1);
            chosen = i;
        }
    }
    return chosen;
}

TEST(the_tables_move_among_the_open_characters_and_cancel_to_result)
{
    MenuSetup_Start("scores");
    M_OpenScores();
    CHECK_EQ_INT(M_Chosen(), 0);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(M_Chosen(), 1);
    // Left from the first entry wraps past the closed ones to the fifth.
    M_PressTimes(m_Left, 2);
    CHECK_EQ_INT(M_Chosen(), 4);
    MenuSetup_Tick(m_Bomb);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_SCORES));
    MenuSetup_Run(8);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(g_Menu->help, M_RESULT_DOWNS + 1);
    MenuSetup_Stop();
}

TEST(ten_buttons_open_every_character_and_another_starts_over)
{
    MenuSetup_Start("scores_cheat");
    M_OpenScores();
    const BUTTONS_SAMPLE d = { .cheat = true };
    const BUTTONS_SAMPLE s = { .unlock_end = true };
    const BUTTONS_SAMPLE q = { .quit = true };
    const BUTTONS_SAMPLE r = { .retry = true };
    M_PressTimes(d, 3);
    MenuSetup_Press(m_Shoot);
    M_PressTimes(d, 3);
    M_PressTimes(s, 4);
    MenuSetup_Press(q);
    MenuSetup_Press(r);
    CHECK(g_Progress->play_stats.story_open[13] == 0);
    MenuSetup_Tick(r);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_EXTEND);
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK(stats->story_open[13] != 0);
    CHECK(stats->extra_open[13] != 0);
    CHECK(stats->versus_open[15] != 0);
    MenuSetup_Stop();
}

TEST(the_tables_fade_in_with_each_difficulty_title_and_entry)
{
    MenuSetup_Start("scores_draw");
    M_OpenScores();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    CHECK_EQ_INT(g_AsciiText->string_count, 30);
    const ASCII_STRING *const title = &g_AsciiText->strings[0];
    CHECK_EQ_STR(title->text, "Easy Ranking");
    CHECK_EQ_INT(title->color, (9u * 255 / 30) << 24 | 0xd0ffd0);
    CHECK(strncmp(g_AsciiText->strings[1].text, "1st ", 4) == 0);
    CHECK_EQ_STR(g_AsciiText->strings[24].text, "Extra Ranking");
    CHECK_EQ_INT(g_AsciiText->strings[25].color & 0xffffff, 0xc0f0ff);
    MenuSetup_Stop();
}
