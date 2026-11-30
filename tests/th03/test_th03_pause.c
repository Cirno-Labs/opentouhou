#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/input.h"
#include "th03/scheduler.h"
#include "th03/screens/pause.h"

static int16_t m_Events[16];
static size_t m_Count;

void Audio_ResetEffects(void)
{
    m_Events[m_Count++] = -1;
}

void Audio_PlayEffect(const int16_t sound)
{
    m_Events[m_Count++] = sound;
}

void Audio_UpdateEffects(void)
{
    m_Events[m_Count++] = -2;
}

static void M_Init(void)
{
    m_Count = 0;
    Pause_Init();
    Palette_Init();
    Palette_SetTone(150);
}

TEST(quit_waits_for_all_keys_to_release_and_wins_over_resume)
{
    M_Init();
    Pause_Begin(false);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(m_Events[0], -1);
    CHECK_EQ_INT(m_Events[1], 21);
    CHECK_EQ_INT(m_Events[2], -2);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL | GAME_KEY_Q), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_SHOT), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_Q | GAME_KEY_CANCEL), PAUSE_QUIT);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(resume_waits_an_edge_after_release_then_flushes_one_exit_beep)
{
    M_Init();
    Pause_Begin(false);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_SHOT), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_Q), PAUSE_RESUME);
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(m_Events[3], -1);
    CHECK_EQ_INT(m_Events[4], 21);
    CHECK_EQ_INT(m_Events[5], -2);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL), PAUSE_RESUME);
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(cpu_quit_shows_all_eighteen_existing_fade_steps_without_beeping)
{
    M_Init();
    const GFX_COLOR before = g_Video->palette[15];
    Pause_Begin(true);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, before.red);
    for (uint8_t edge = 0; edge < 18; edge++) {
        CHECK_EQ_INT(
            Pause_Update(GAME_KEY_Q | GAME_KEY_CANCEL),
            edge < 17 ? PAUSE_WAIT : PAUSE_QUIT);
        const int16_t tone = edge < 17 ? 100 - edge * 6 : 0;
        CHECK_EQ_INT(g_Palette->tone, tone);
        CHECK_EQ_INT(g_Video->palette[15].red, (10 * tone / 100) * 17);
    }
    CHECK_EQ_INT(m_Count, 0);
}

typedef struct {
    SCHEDULER scheduler;
    WAIT_CLOCK clock;
    uint16_t keys;
    uint8_t updates;
    uint8_t flashes;
    uint8_t draws;
    uint8_t presents;
    uint8_t warnings;
    bool begin_flash;
} BATTLE;

static void M_BattleUpdate(void *const context)
{
    BATTLE *const battle = context;
    battle->updates++;
}

static void M_BattlePause(void *const context)
{
    Pause_Begin(false);
}

static bool M_BattlePaused(void *const context)
{
    BATTLE *const battle = context;
    const PAUSE_RESULT result = Pause_Update(battle->keys);
    if (result == PAUSE_QUIT) {
        battle->scheduler.quit_requested = true;
    }
    return result == PAUSE_WAIT;
}

static bool M_BattleBeginFlash(void *const context)
{
    BATTLE *const battle = context;
    const bool begin = battle->begin_flash;
    battle->begin_flash = false;
    return begin;
}

static bool M_BattleFlash(void *const context)
{
    BATTLE *const battle = context;
    battle->flashes++;
    return battle->flashes < 27;
}

static void M_BattleWarnings(void *const context)
{
    BATTLE *const battle = context;
    battle->warnings++;
}

static SCHEDULER_RESULT M_BattleDraw(void *const context)
{
    BATTLE *const battle = context;
    battle->draws++;
    return SCHEDULER_RUNNING;
}

static void M_BattlePresent(void *const context, const uint8_t page)
{
    BATTLE *const battle = context;
    battle->presents++;
}

static void M_BattleNoop(void *const context)
{
}

static SCHEDULER_RESULT M_BattleRefresh(
    BATTLE *const battle, const uint16_t keys)
{
    const SCHEDULER_SERVICES services = {
        .update = M_BattleUpdate,
        .begin_pause = M_BattlePause,
        .pause_refresh = M_BattlePaused,
        .begin_warning = M_BattleBeginFlash,
        .warning_refresh = M_BattleFlash,
        .warnings = M_BattleWarnings,
        .background = M_BattleNoop,
        .draw = M_BattleDraw,
        .present = M_BattlePresent,
        .advance = M_BattleNoop,
        .context = battle,
    };
    battle->keys = keys;
    Wait_VSync(&battle->clock);
    return Scheduler_Refresh(
        &battle->scheduler, &battle->clock, &services,
        (keys & GAME_KEY_CANCEL) != 0);
}

TEST(resuming_inside_a_flash_consumes_the_interrupted_cancel_check_once)
{
    M_Init();
    BATTLE battle = { .begin_flash = true };
    Scheduler_Init(&battle.scheduler);
    M_BattleRefresh(&battle, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL);
    M_BattleRefresh(&battle, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL);
    M_BattleRefresh(&battle, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL);
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(battle.flashes, 1);
    CHECK_EQ_INT(battle.updates, 1);
    CHECK_EQ_INT(battle.warnings, 0);
    CHECK_EQ_INT(battle.draws, 0);
    CHECK_EQ_INT(battle.scheduler.frame, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL);
    CHECK_EQ_INT(m_Count, 9);
    CHECK_EQ_INT(battle.flashes, 1);
}

TEST(quitting_inside_a_flash_finishes_it_and_the_interrupted_iteration_once)
{
    M_Init();
    BATTLE battle = { .begin_flash = true };
    Scheduler_Init(&battle.scheduler);
    M_BattleRefresh(&battle, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL);
    M_BattleRefresh(&battle, 0);
    M_BattleRefresh(&battle, GAME_KEY_CANCEL | GAME_KEY_Q);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(battle.flashes, 1);
    for (uint8_t edge = 1; edge < 27; edge++) {
        CHECK_EQ_INT(M_BattleRefresh(&battle, 0), SCHEDULER_RUNNING);
    }
    CHECK_EQ_INT(battle.updates, 1);
    CHECK_EQ_INT(battle.flashes, 27);
    CHECK_EQ_INT(battle.warnings, 1);
    CHECK_EQ_INT(battle.draws, 1);
    CHECK_EQ_INT(battle.presents, 1);
    CHECK_EQ_INT(battle.scheduler.frame, 1);
    CHECK_EQ_INT(M_BattleRefresh(&battle, 0), SCHEDULER_QUIT);
    CHECK_EQ_INT(battle.updates, 1);
    CHECK_EQ_INT(battle.draws, 1);
}
