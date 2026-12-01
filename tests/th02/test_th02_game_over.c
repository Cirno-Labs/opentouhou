#include "tests/test.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_vsync.h"
#include "th02/input.h"
#include "th02/screens/game_over.h"
#include "th02/wait.h"

#include <string.h>

typedef struct {
    SESSION session;
} FIXTURE;

static void M_Begin(FIXTURE *const f)
{
    TestPalette_Zero();
    Text_InitRam();
    memset(f, 0, sizeof(*f));
    f->session.rank = 1;
    Palette_SetToneQuiet(100);
    TestVSync_Set(0, 65520, 0);
    GameOver_Begin(&f->session);
}

static GAME_OVER_RESULT M_Frame(const uint16_t keys)
{
    Wait_VSync();
    return GameOver_Update(keys).result;
}

static void M_Register(void)
{
    for (size_t frame = 0; frame < 124; frame++) {
        CHECK_EQ_INT(M_Frame(0), GAME_OVER_WAIT);
    }
    CHECK_EQ_INT(GameOver_Update(GAME_KEY_BOMB).result, GAME_OVER_NAME);
}

TEST(overlays_and_animation_wait_before_accepting_held_input)
{
    FIXTURE f;
    M_Begin(&f);
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (size_t frame = 0; frame < 124; frame++) {
        CHECK_EQ_INT(GameOver_Update(GAME_KEY_SHOT).result, GAME_OVER_WAIT);
        static TEST_TRAM saved;
        TestTram_Read(&saved);
        CHECK_EQ_INT(GameOver_Update(GAME_KEY_SHOT).result, GAME_OVER_WAIT);
        CHECK(TestTram_Equals(&saved));
        const GAME_OVER_RESULT result = M_Frame(GAME_KEY_SHOT);
        CHECK_EQ_INT(g_Palette->tone, frame < 41 ? 100 : 50);
        CHECK_EQ_INT(result, frame == 123 ? GAME_OVER_NAME : GAME_OVER_WAIT);
    }
    CHECK_EQ_INT(g_WaitVSync->count2, 108);
    CHECK_EQ_INT(GameOver_Update(0).result, GAME_OVER_NAME);
    GameOver_Resume();
    CHECK_EQ_INT(TestTram_Attribute(14 * 80 + 24), 0xe5);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 25), 0xe1);
    CHECK_EQ_INT(GameOver_Update(GAME_KEY_SHOT).result, GAME_OVER_WAIT);
    CHECK_EQ_INT(M_Frame(GAME_KEY_OK), GAME_OVER_WAIT);
    CHECK_EQ_INT(M_Frame(0), GAME_OVER_WAIT);
    CHECK_EQ_INT(M_Frame(GAME_KEY_OK), GAME_OVER_RESUME);
    CHECK_EQ_INT(GameOver_Update(GAME_KEY_CANCEL).result, GAME_OVER_RESUME);
    CHECK_EQ_INT(f.session.continues_used, 0);
}

TEST(down_wins_over_up_and_cancel_wins_over_confirmation)
{
    for (size_t cancel = 0; cancel < 2; cancel++) {
        FIXTURE f;
        M_Begin(&f);
        M_Register();
        GameOver_Resume();
        CHECK_EQ_INT(GameOver_Update(0).result, GAME_OVER_WAIT);
        CHECK_EQ_INT(M_Frame(GAME_KEY_UP | GAME_KEY_DOWN), GAME_OVER_WAIT);
        CHECK_EQ_INT(TestTram_Attribute(14 * 80 + 24), 0xe1);
        CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 25), 0xe5);
        const uint16_t keys = cancel != 0
            ? GAME_KEY_UP | GAME_KEY_SHOT | GAME_KEY_CANCEL
            : GAME_KEY_OK;
        CHECK_EQ_INT(M_Frame(keys), GAME_OVER_EXIT);
    }
}

TEST(extra_and_three_used_credits_skip_the_prompt)
{
    for (size_t extra = 0; extra < 2; extra++) {
        FIXTURE f;
        M_Begin(&f);
        f.session.rank = extra != 0 ? SESSION_EXTRA_RANK : 1;
        f.session.continues_used = extra != 0 ? 0 : 3;
        M_Register();
        GameOver_Resume();
        CHECK_EQ_INT(GameOver_Update(GAME_KEY_SHOT).result, GAME_OVER_EXIT);
        CHECK_EQ_INT(g_Palette->tone, 50);
    }
}
