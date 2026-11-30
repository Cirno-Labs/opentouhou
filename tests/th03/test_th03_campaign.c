#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/saves.h"
#include "th03/collision.h"
#include "th03/display/palette.h"
#include "th03/hooks.h"
#include "th03/player.h"
#include "th03/program.h"
#include "th03/random.h"
#include "th03/score.h"

#include "shell/null.h"

static SESSION *m_Session;

static void M_Start(void *const context, SESSION *const session)
{
    m_Session = session;
}

static void M_Ticks(INPUT_SAMPLE input[2], const size_t count)
{
    for (size_t frame = 0; frame < count; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
}

static void M_Clear(const uint8_t character, const uint8_t credits)
{
    FakeShell_Reset();
    fake_ScoresSaved = 0;
    Hooks_Set((HOOKS) { .on_start = M_Start });
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    M_Ticks(input, 210);
    input[0].ok = true;
    M_Ticks(input, 30);
    input[0].ok = false;
    input[0].shot = true;
    PROGRAM_VIEW view;
    for (size_t frame = 0; frame < 600; frame++) {
        M_Ticks(input, 1);
        Program_GetView(&view);
        if (view.program == PROGRAM_MAIN) {
            break;
        }
    }
    CHECK_EQ_INT(view.program, PROGRAM_MAIN);
    m_Session->stage = 8;
    m_Session->paletted[0] = character * 2 + 1;
    m_Session->credits = credits;
    m_Session->cpu[1] = false;
    Score_Add(0, 12345);
    RANDOM random;
    Random_Init(&random, 1);
    const PLAYER_INPUT player_input = { .palette_tone = 100 };
    for (uint8_t hit = 0; hit < 5; hit++) {
        for (uint8_t tick = 0; tick < 110; tick++) {
            Player_Update(1, 0, &random, m_Session, &player_input);
        }
        Collision_Clear();
        Collision_Rectangle(1, Player_GetCenter(1), 32, 32);
        CHECK(Player_CheckHit(1, m_Session, 0, 100, 0, false).hit);
    }
    m_Session->cpu[1] = true;
    input[0].shot = false;
    input[0].ok = true;
    for (size_t frame = 0; frame < 900; frame++) {
        M_Ticks(input, 1);
        Program_GetView(&view);
        if (view.program == PROGRAM_MAINL) {
            break;
        }
    }
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(view.input.players[1], 0);
    input[0].ok = false;
    CHECK_EQ_INT(m_Session->stage, 9);
    bool story = false;
    for (size_t frame = 0; frame < 200; frame++) {
        M_Ticks(input, 1);
        if (g_Palette->tone == 30 + character) {
            story = true;
            break;
        }
    }
    CHECK(story);
    Program_GetView(&view);
    CHECK_EQ_INT(view.count2, 97);
    input[0].ok = true;
    for (size_t frame = 0; frame < 7000; frame++) {
        M_Ticks(input, 1);
        if (m_Session->stage == 99) {
            break;
        }
    }
    CHECK_EQ_INT(m_Session->stage, 99);
    CHECK_EQ_INT(m_Session->credits, credits);
    CHECK_EQ_INT(fake_ScoresSaved, 0);
    input[0].ok = false;
    M_Ticks(input, 60);
    for (size_t letter = 0; letter < 8; letter++) {
        input[0].ok = true;
        M_Ticks(input, 3);
        input[0].ok = false;
        M_Ticks(input, 3);
    }
    input[0].cancel = true;
    M_Ticks(input, 3);
    input[0].cancel = false;
    CHECK_EQ_INT(fake_ScoresSaved, 0);
    bool bonus = false;
    for (size_t frame = 0; frame < 200; frame++) {
        const bool saving = fake_ScoresSaved == 0;
        M_Ticks(input, 1);
        Program_GetView(&view);
        if (saving && fake_ScoresSaved == 1 && credits == 3 && character < 7) {
            CHECK_EQ_INT(view.count1, 0);
        }
        bonus |= fake_ScoresSaved == 1 && g_Palette->tone == 40;
        if (view.program == PROGRAM_OPENING) {
            break;
        }
    }
    CHECK_EQ_INT(fake_ScoresSaved, 1);
    CHECK(fake_SavedScore >= 12345);
    static const char *const names[] = {
        "REIMU   ", "MIMA    ", "MARISA  ", "ELEN    ", "KOTOHIME",
        "KANA    ", "RIKAKO  ", "CHIYURI ", "YUMEMI  ",
    };
    CHECK_EQ_STR(fake_SavedName, names[character]);
    CHECK_EQ_INT(bonus, credits == 3 && character < 7);
    CHECK_EQ_INT(view.program, PROGRAM_OPENING);
    CHECK_EQ_INT(m_Session->stage, 99);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(controlled_clears_cover_all_characters_registration_and_bonus_branches)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    g_Settings.fix_debouncing = false;
    for (uint8_t character = 0; character < 9; character++) {
        M_Clear(character, 3);
    }
    for (uint8_t credits = 0; credits < 3; credits++) {
        M_Clear(credits, credits);
    }
    g_Settings = saved;
}
