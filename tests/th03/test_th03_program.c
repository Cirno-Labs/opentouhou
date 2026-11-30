#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/data.h"
#include "tests/th03/fakes/saves.h"
#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/hooks.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/program.h"
#include "th03/random.h"
#include "th03/score.h"
#include "th03/screens/main_menu.h"
#include "th03/screens/selection.h"

#include "core/audio.h"
#include "core/audio/backend.h"
#include "shell/null.h"

#include <SDL3/SDL.h>

static RESULT M_InitReference(void)
{
    g_Settings.fix_debouncing = false;
    return g_GameDesc.init();
}

static size_t m_Starts;
static size_t m_Edges;
static SESSION *m_Session;

static void M_Capture(void *const context, SESSION *const session)
{
    m_Session = session;
}

static void M_Start(void *const context, SESSION *const session)
{
    m_Starts++;
    m_Session = session;
    session->seed = 0x12345678;
}

static void M_VSync(void *const context)
{
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.count1, 0);
    CHECK_EQ_INT(view.count2, m_Edges);
    CHECK_EQ_INT(g_Text->blink_frame, m_Edges & 127);
    CHECK_EQ_INT(view.seed, 0x12345678);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(view.input.players[1], 0);
    m_Edges++;
}

TEST(startup_ticks_and_shutdown_repeat)
{
    for (size_t run = 0; run < 2; run++) {
        FakeShell_Reset();
        CHECK(Result_Ignore(M_InitReference()));
        INPUT_SAMPLE samples[2] = {};
        for (size_t i = 0; i < 60; i++) {
            samples[0].frame_microseconds += 16667;
            CHECK(g_GameDesc.tick(samples));
        }
        PROGRAM_VIEW view;
        Program_GetView(&view);
        CHECK_EQ_INT(g_Text->blink_frame, 56);
        CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
        CHECK_EQ_INT(view.paletted[0], 0);
        for (size_t i = 0; i < 150; i++) {
            CHECK(g_GameDesc.tick(samples));
        }
        Program_GetView(&view);
        CHECK_EQ_INT(view.program, PROGRAM_OPENING);
        CHECK(view.seed > 0);
        samples[0].cancel = true;
        bool running = true;
        for (size_t i = 0; i < 30 && running; i++) {
            running = g_GameDesc.tick(samples);
        }
        CHECK(!running);
        CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
        g_GameDesc.shutdown();
        g_GameDesc.shutdown();
        CHECK(!g_GameDesc.tick(samples));
        NullShell_CloseFiles();
    }
}

static void M_Mix(float *const samples, const uint32_t frames)
{
    const Uint64 deadline = SDL_GetTicks() + 5000;
    while (!AudioBackend_Mix(samples, frames)) {
        if (SDL_GetTicks() >= deadline) {
            TEST_FAIL("audio mixer lock timeout");
            return;
        }
        SDL_Delay(1);
    }
}

TEST(effect_pcm_uses_sampled_elapsed_time_and_shutdown_unbinds_it)
{
    FakeShell_Reset();
    CHECK(Result_Ignore(Audio_Init()));
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].origin_microseconds = 1000000;
    samples[0].frame_microseconds = 1000000;
    CHECK(g_GameDesc.tick(samples));
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    samples[0].frame_microseconds += 50000;
    CHECK(g_GameDesc.tick(samples));
    float pcm[4800];
    M_Mix(pcm, 2400);
    bool audible = false;
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        audible |= pcm[i] != 0;
    }
    CHECK(audible);
    CHECK(g_GameDesc.tick(samples));
    M_Mix(pcm, 2400);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    g_GameDesc.shutdown();
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    M_Mix(pcm, 2400);
    for (size_t i = 0; i < ARRAY_SIZE(pcm); i++) {
        CHECK(pcm[i] == 0);
    }
    Audio_Shutdown();
    NullShell_CloseFiles();
}

TEST(failed_startup_can_be_shutdown_and_retried)
{
    g_Settings.rank = 4;
    CHECK(!Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    g_Settings.rank = 0;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    CHECK_EQ_INT(g_GameDesc.data_file_count, 2);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "夢時空1.DAT");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "夢時空2.DAT");
}

TEST(archive_failure_is_reported_before_the_program_can_tick)
{
    fake_DataFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(!g_GameDesc.tick(input));
    g_GameDesc.shutdown();
    fake_DataFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(music_load_failure_can_be_shutdown_and_retried)
{
    fake_MusicFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    g_GameDesc.shutdown();
    fake_MusicFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(invalid_scores_fail_before_the_program_can_tick_and_allow_retry)
{
    fake_ScoresFailure = true;
    CHECK(!Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    CHECK(!g_GameDesc.tick(samples));
    g_GameDesc.shutdown();
    fake_ScoresFailure = false;
    CHECK(Result_Ignore(M_InitReference()));
    g_GameDesc.shutdown();
    NullShell_CloseFiles();
}

TEST(unlocks_are_loaded_into_the_resident_session)
{
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    fake_CharactersUnlocked = true;
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    CHECK(m_Session->characters_unlocked);
    g_GameDesc.shutdown();
    fake_CharactersUnlocked = false;
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(original_settings_are_imported_before_the_resident_session_begins)
{
    const SETTINGS saved = g_Settings;
    fake_ImportSettings = true;
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    CHECK_EQ_INT(m_Session->options.music, 0);
    CHECK_EQ_INT(m_Session->options.rank, 3);
    CHECK_EQ_INT(m_Session->options.keys, 2);
    g_GameDesc.shutdown();
    fake_ImportSettings = false;
    Hooks_Set((HOOKS) {});
    g_Settings = saved;
    NullShell_CloseFiles();
}

TEST(score_view_handoff_saves_once_and_returns_to_a_fresh_opening_process)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    FakeShell_Reset();
    fake_ScoresSaved = 0;
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    for (size_t frame = 0; frame < 210; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    for (size_t move = 0; move < 3; move++) {
        input[0].down = true;
        for (size_t frame = 0; frame < (move == 0 ? 30 : 8); frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].down = false;
        for (size_t frame = 0; frame < 8; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
    }
    CHECK_EQ_INT(MainMenu_GetView().selection, 3);
    input[0].ok = true;
    for (size_t frame = 0; frame < 80; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK(m_Session->show_scores);
    CHECK_EQ_INT(m_Session->stage, 255);
    CHECK_EQ_INT(fake_ScoresSaved, 0);
    input[0].ok = false;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].shot = true;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].shot = false;
    for (size_t frame = 0; frame < 100; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_OPENING);
    CHECK_EQ_INT(fake_ScoresSaved, 1);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    g_Settings = saved;
    NullShell_CloseFiles();
}

TEST(replay_hooks_start_once_and_sample_before_each_delivered_edge)
{
    m_Starts = 0;
    m_Edges = 0;
    Hooks_Set((HOOKS) { .on_start = M_Start, .on_vsync = M_VSync });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE samples[2] = {};
    samples[0].p1_up = true;
    samples[0].shot = true;
    samples[0].p2_down = true;
    samples[0].p2_bomb = true;
    for (size_t frame = 0; frame < 60; frame++) {
        CHECK(g_GameDesc.tick(samples));
    }
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(m_Edges, 56);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

static void M_StartVersus(void *const context, SESSION *const session)
{
    m_Session = session;
    session->mode = SESSION_TWO_PLAYER;
    session->demo = 0;
}

TEST(versus_restart_skips_title_and_cancel_returns_to_cold_title)
{
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_StartVersus });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(Selection_GetKind(), SELECTION_TWO_PLAYER);
    CHECK(!m_Session->cpu[0]);
    CHECK(!m_Session->cpu[1]);
    input[0].cancel = true;
    for (size_t i = 0; i < 55; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.mode, SESSION_NONE);
    CHECK(m_Session->fast_title);
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK(g_Palette->tone < 100);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(main_story_handoff_and_cancel_resume_the_opening_process)
{
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    for (size_t i = 0; i < 210; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = true;
    PROGRAM_VIEW view;
    for (size_t i = 0; i < 30; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(Selection_GetKind(), SELECTION_STORY);
    CHECK_EQ_INT(view.mode, SESSION_STORY);
    CHECK_EQ_INT(view.paletted[1], 255);
    CHECK(m_Session->cpu[1]);
    CHECK(!m_Session->cpu[0]);
    input[0].ok = false;
    input[0].cancel = true;
    for (size_t i = 0; i < 45; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    Program_GetView(&view);
    CHECK_EQ_INT(view.mode, SESSION_STORY);
    CHECK(m_Session->fast_title);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(story_selection_completes_into_mainl_with_fresh_replay_clock_and_input)
{
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    for (size_t i = 0; i < 210; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = true;
    for (size_t i = 0; i < 30; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = false;
    input[0].shot = true;
    PROGRAM_VIEW view;
    Program_GetView(&view);
    for (size_t i = 0; i < 200 && view.paletted[1] == 255; i++) {
        CHECK(g_GameDesc.tick(input));
        Program_GetView(&view);
    }
    CHECK_EQ_INT(view.program, PROGRAM_MAINL);
    CHECK_EQ_INT(view.paletted[0], 1);
    CHECK_EQ_INT(view.paletted[1], m_Session->opponents[0]);
    CHECK(Session_Character(view.paletted[1]) >= 0);
    CHECK_EQ_INT(view.count1, 0);
    CHECK_EQ_INT(view.count2, 0);
    CHECK_EQ_INT(view.input.single, 0);
    CHECK_EQ_INT(view.input.players[0], 0);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 1);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(story_intro_hands_off_to_a_native_battle_that_accepts_player_controls)
{
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    for (size_t i = 0; i < 210; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = true;
    for (size_t i = 0; i < 30; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = false;
    input[0].shot = true;
    PROGRAM_VIEW view;
    for (size_t i = 0; i < 600; i++) {
        CHECK(g_GameDesc.tick(input));
        Program_GetView(&view);
        if (view.program == PROGRAM_MAIN) {
            break;
        }
    }
    CHECK_EQ_INT(view.program, PROGRAM_MAIN);
    CHECK_EQ_INT(g_Video->mode, VIDEO_200_LINES);
    input[0].shot = false;
    input[0].right = true;
    const int16_t before = Player_GetCenter(0).x;
    for (size_t i = 0; i < 8; i++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK(Player_GetCenter(0).x > before);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
}

TEST(controlled_loss_runs_winner_before_story_scores_or_versus_selection)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    for (size_t versus = 0; versus < 2; versus++) {
        FakeShell_Reset();
        fake_ScoresSaved = 0;
        Hooks_Set((HOOKS) { .on_start = M_Capture });
        CHECK(Result_Ignore(M_InitReference()));
        INPUT_SAMPLE input[2] = {};
        for (size_t frame = 0; frame < 210; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].ok = true;
        for (size_t frame = 0; frame < 30; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].ok = false;
        input[0].shot = true;
        PROGRAM_VIEW view;
        for (size_t frame = 0; frame < 600; frame++) {
            CHECK(g_GameDesc.tick(input));
            Program_GetView(&view);
            if (view.program == PROGRAM_MAIN) {
                break;
            }
        }
        CHECK_EQ_INT(view.program, PROGRAM_MAIN);
        m_Session->lives = 0;
        if (versus != 0) {
            m_Session->mode = SESSION_TWO_PLAYER;
        }
        Score_Add(0, 12345);
        RANDOM random;
        Random_Init(&random, 1);
        const PLAYER_INPUT player_input = { .palette_tone = 100 };
        for (size_t round = 0; round <= versus; round++) {
            for (uint8_t hit = 0; hit < 5; hit++) {
                for (uint8_t tick = 0; tick < 110; tick++) {
                    Player_Update(0, 0, &random, m_Session, &player_input);
                }
                Collision_Clear();
                Collision_Rectangle(0, Player_GetCenter(0), 32, 32);
                CHECK(Player_CheckHit(0, m_Session, 0, 100, 0, false).hit);
            }
            input[0].shot = false;
            for (size_t frame = 0; frame < 900; frame++) {
                CHECK(g_GameDesc.tick(input));
                Program_GetView(&view);
                if (view.program == PROGRAM_MAINL) {
                    break;
                }
            }
        }
        CHECK_EQ_INT(view.program, PROGRAM_MAINL);
        CHECK(!m_Session->show_scores);
        CHECK_EQ_INT(m_Session->stage, 1);
        CHECK_EQ_INT(fake_ScoresSaved, 0);
        input[0].ok = true;
        for (size_t frame = 0; frame < 210; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].ok = false;
        for (size_t frame = 0; frame < 50; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        if (versus != 0) {
            Program_GetView(&view);
            CHECK_EQ_INT(view.program, PROGRAM_OPENING);
            CHECK_EQ_INT(view.mode, SESSION_TWO_PLAYER);
            CHECK_EQ_INT(Selection_GetKind(), SELECTION_TWO_PLAYER);
            CHECK_EQ_INT(fake_ScoresSaved, 0);
        } else {
            for (size_t letter = 0; letter < 8; letter++) {
                input[0].ok = true;
                for (size_t frame = 0; frame < 3; frame++) {
                    CHECK(g_GameDesc.tick(input));
                }
                input[0].ok = false;
                for (size_t frame = 0; frame < 3; frame++) {
                    CHECK(g_GameDesc.tick(input));
                }
            }
            input[0].cancel = true;
            for (size_t frame = 0; frame < 3; frame++) {
                CHECK(g_GameDesc.tick(input));
            }
            input[0].cancel = false;
            for (size_t frame = 0; frame < 100; frame++) {
                CHECK(g_GameDesc.tick(input));
            }
            CHECK_EQ_INT(fake_ScoresSaved, 1);
            CHECK_EQ_INT(fake_SavedScore, 12345);
            CHECK_EQ_STR(fake_SavedName, "REIMU   ");
            CHECK_EQ_INT(m_Session->stage, 1);
            CHECK_EQ_INT(m_Session->credits, 3);
            input[0].ok = true;
            for (size_t frame = 0; frame < 60; frame++) {
                CHECK(g_GameDesc.tick(input));
            }
            CHECK_EQ_INT(m_Session->stage, 0);
            CHECK_EQ_INT(m_Session->credits, 2);
            CHECK_EQ_INT(m_Session->lives, 2);
            CHECK_EQ_INT(m_Session->scores[0][0], 0);
        }
        g_GameDesc.shutdown();
        Hooks_Set((HOOKS) {});
        NullShell_CloseFiles();
    }
    g_Settings = saved;
}

TEST(controlled_story_wins_prepare_the_next_background_or_play_each_dialogue)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    for (int32_t part = -1; part < 2; part++) {
        FakeShell_Reset();
        Hooks_Set((HOOKS) { .on_start = M_Capture });
        CHECK(Result_Ignore(M_InitReference()));
        INPUT_SAMPLE input[2] = {};
        for (size_t frame = 0; frame < 210; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].ok = true;
        for (size_t frame = 0; frame < 30; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].ok = false;
        input[0].shot = true;
        PROGRAM_VIEW view;
        for (size_t frame = 0; frame < 600; frame++) {
            CHECK(g_GameDesc.tick(input));
            Program_GetView(&view);
            if (view.program == PROGRAM_MAIN) {
                break;
            }
        }
        CHECK_EQ_INT(view.program, PROGRAM_MAIN);
        m_Session->stage = 6 + part;
        m_Session->opponents[6] = 3;
        m_Session->opponents[7] = 15;
        m_Session->opponents[8] = 17;
        m_Session->cpu[1] = false;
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
        bool dialogue = false;
        bool fresh_dialogue = false;
        for (size_t frame = 0; frame < 1400; frame++) {
            CHECK(g_GameDesc.tick(input));
            Program_GetView(&view);
            if (part == 1 && view.program == PROGRAM_MAINL
                && view.count2 == 0) {
                fresh_dialogue = true;
                CHECK_EQ_INT(view.input.single, GAME_KEY_OK);
            }
            if (view.program == PROGRAM_MAINL
                && (part >= 0 ? g_Palette->tone == 10 + part
                              : g_Palette->tone == 100
                            && g_Video->pages[1][0] == 6)) {
                dialogue = true;
                break;
            }
        }
        CHECK(dialogue);
        if (part == 1) {
            CHECK(fresh_dialogue);
        }
        if (part >= 0) {
            CHECK_EQ_INT(view.count2, part == 0 ? 185 : 1);
            CHECK_EQ_INT(view.input.single, GAME_KEY_OK);
        }
        CHECK_EQ_INT(m_Session->stage, 7 + part);
        CHECK_EQ_INT(
            m_Session->paletted[1],
            part < 0        ? 3
                : part == 0 ? 15
                            : 17);
        if (part < 0) {
            CHECK_EQ_INT(g_Video->drawing_page, 1);
            CHECK_EQ_INT(g_Video->visible_page, 0);
            CHECK_EQ_INT(g_Video->pages[0][0], 0);
            CHECK_EQ_INT(view.input.single, GAME_KEY_OK);
        }
        for (size_t frame = 0; frame < 600; frame++) {
            CHECK(g_GameDesc.tick(input));
            Program_GetView(&view);
            if (view.program == PROGRAM_MAIN) {
                break;
            }
        }
        CHECK_EQ_INT(view.program, PROGRAM_MAIN);
        g_GameDesc.shutdown();
        Hooks_Set((HOOKS) {});
        NullShell_CloseFiles();
    }
    g_Settings = saved;
}

TEST(music_room_returns_to_the_same_opening_menu_iteration)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    CHECK(Result_Ignore(M_InitReference()));
    INPUT_SAMPLE input[2] = {};
    for (size_t frame = 0; frame < 210; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    for (size_t move = 0; move < 2; move++) {
        input[0].down = true;
        for (size_t frame = 0; frame < (move == 0 ? 30 : 8); frame++) {
            CHECK(g_GameDesc.tick(input));
        }
        input[0].down = false;
        for (size_t frame = 0; frame < 8; frame++) {
            CHECK(g_GameDesc.tick(input));
        }
    }
    CHECK_EQ_INT(MainMenu_GetView().selection, 2);
    input[0].ok = true;
    for (size_t frame = 0; frame < 12; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    PROGRAM_VIEW entered;
    Program_GetView(&entered);
    CHECK_EQ_INT(entered.program, PROGRAM_OPENING);
    CHECK_EQ_INT(g_Video->pages[g_Video->visible_page][0] & 14, 8);
    input[0].ok = false;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].cancel = true;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    PROGRAM_VIEW held;
    Program_GetView(&held);
    CHECK_EQ_INT(held.seed, entered.seed);
    CHECK(held.count2 > entered.count2);
    CHECK_EQ_INT(g_Video->pages[g_Video->visible_page][0] & 14, 8);
    input[0].cancel = false;
    for (size_t frame = 0; frame < 100; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK_EQ_INT(g_Video->pages[g_Video->visible_page][0], 0);
    CHECK_EQ_INT(g_Palette->tone, 100);
    input[0].ok = true;
    for (size_t frame = 0; frame < 30; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].ok = false;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    CHECK_EQ_INT(MainMenu_GetView().selection, 2);
    CHECK_EQ_INT(g_FakeShell.save_settings_requests, 0);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    g_Settings = saved;
    NullShell_CloseFiles();
}

TEST(native_debouncing_blocks_held_shot_across_menu_and_selection_entries)
{
    const SETTINGS saved = g_Settings;
    FakeShell_Reset();
    Hooks_Set((HOOKS) { .on_start = M_Capture });
    g_Settings.music = 0;
    g_Settings.fix_debouncing = true;
    CHECK(Result_Ignore(g_GameDesc.init()));
    INPUT_SAMPLE input[2] = {};
    for (size_t frame = 0; frame < 210; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].shot = true;
    for (size_t frame = 0; frame < 200; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK_EQ_INT(m_Session->mode, SESSION_NONE);
    CHECK_EQ_INT(m_Session->paletted[0], 0);
    input[0].shot = false;
    for (size_t frame = 0; frame < 6; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].shot = true;
    for (size_t frame = 0; frame < 100; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK_EQ_INT(m_Session->mode, SESSION_STORY);
    CHECK_EQ_INT(m_Session->paletted[0], 0);
    input[0].shot = false;
    for (size_t frame = 0; frame < 6; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    input[0].shot = true;
    for (size_t frame = 0; frame < 100; frame++) {
        CHECK(g_GameDesc.tick(input));
    }
    CHECK_EQ_INT(m_Session->paletted[0], 1);
    g_GameDesc.shutdown();
    Hooks_Set((HOOKS) {});
    NullShell_CloseFiles();
    g_Settings = saved;
}
