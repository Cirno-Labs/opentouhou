#include "th03/session.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "pc98/zun/random.h"

#include <string.h>

static const uint8_t m_Decisive[] = { 1, 0, 0, 2, 0, 3, 5, 4, 6 };
static const uint8_t m_DemoPairings[4][2] = {
    { 3, 1 },
    { 5, 13 },
    { 7, 11 },
    { 9, 5 },
};

static const uint32_t m_DemoSeeds[] = { 600, 1000, 3200, 500 };

static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

void Session_Init(const SETTINGS *const settings)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.options = *settings;
    m_Session.cpu[1] = true;
    m_Session.skill = 70;
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_MarkLogoShown(void)
{
    m_Session.logo_shown = true;
}

int32_t Session_GetCharacter(const uint8_t paletted)
{
    return paletted >= 1 && paletted <= 18 ? (paletted - 1) / 2 : -1;
}

void Session_ReduceSkill(const uint8_t player)
{
    if (player == 0 && m_Session.skill != 0) {
        m_Session.skill--;
    }
}

void Session_BeginStory(void)
{
    m_Session.demo = m_Session.winner = m_Session.stage = STAGE_1;
    m_Session.cpu[0] = false;
    m_Session.cpu[1] = true;
    m_Session.mode = SESSION_STORY;
    m_Session.lives = 2;
    m_Session.show_scores = false;
    m_Session.paletted[1] = 255;
}

RESULT Session_BeginVersus(const uint8_t choice)
{
    FAIL_IF(choice > 2, "Invalid versus mode %u", choice);
    m_Session.cpu[0] = choice == 2;
    m_Session.cpu[1] = choice != 1;
    m_Session.demo = m_Session.winner = m_Session.stage = STAGE_1;
    m_Session.mode = (SESSION_MODE)(0x80 + choice);
    m_Session.show_scores = false;
    return OK;
}

RESULT Session_ChooseOpponents(void)
{
    const int32_t selected = Session_GetCharacter(m_Session.paletted[0]);
    FAIL_IF(selected < 0, "Invalid story character %u", m_Session.paletted[0]);
    FAIL_IF(
        m_Session.options.difficulty < DIFFICULTY_EASY
            || m_Session.options.difficulty > DIFFICULTY_LUNATIC,
        "Invalid rank");
    bool seen[7] = {};
    RANDOM_STATE random = { 0 };
    RandomState_Seed(&random, m_Session.seed);
    for (size_t stage = 0; stage < 6; stage++) {
        uint8_t candidate;
        do {
            candidate = (uint8_t)(RandomState_U15(&random) % 7);
        } while (seen[candidate] || candidate == m_Decisive[selected]);
        seen[candidate] = true;
        m_Session.opponents[stage] = (uint8_t)(candidate * 2 + 1);
        if (m_Session.opponents[stage] == m_Session.paletted[0]) {
            m_Session.opponents[stage]++;
        }
    }
    m_Session.opponents[6] = (uint8_t)(m_Decisive[selected] * 2 + 1);
    m_Session.opponents[7] = m_Session.paletted[0] == 15 ? 16 : 15;
    m_Session.opponents[8] = m_Session.paletted[0] == 17 ? 18 : 17;
    m_Session.paletted[1] = m_Session.opponents[0];
    memset(m_Session.scores, 0, sizeof(m_Session.scores));
    m_Session.credits = 3;
    m_Session.fast_title = false;
    m_Session.skill = (uint8_t)(70 + m_Session.options.difficulty * 25);
    return OK;
}

void Session_BeginDemo(void)
{
    m_Session.cpu[0] = m_Session.cpu[1] = true;
    m_Session.demo = (uint8_t)(m_Session.demo % 4 + 1);
    m_Session.winner = m_Session.stage = STAGE_1;
    m_Session.mode = SESSION_DEMO;
    m_Session.show_scores = false;
    memcpy(
        m_Session.paletted, m_DemoPairings[m_Session.demo - 1],
        sizeof(m_Session.paletted));
    m_Session.seed = m_DemoSeeds[m_Session.demo - 1];
    memset(m_Session.scores, 0, sizeof(m_Session.scores));
}

bool Session_ChooseNextOpponent(void)
{
    if (m_Session.mode != SESSION_STORY || m_Session.winner != 0) {
        return false;
    }
    ASSERT(m_Session.stage <= STAGE_ENDING);
    m_Session.paletted[1] = m_Session.stage == STAGE_ENDING
        ? m_Session.opponent_tail
        : m_Session.opponents[m_Session.stage];
    if (m_Session.stage < STAGE_8
        && Session_GetCharacter(m_Session.paletted[1]) >= CHARACTER_CHIYURI) {
        m_Session.paletted[1] = 1;
    }
    return true;
}

void Session_Reseed(const uint32_t seed)
{
    m_Session.seed = seed;
}

void Session_AdvanceSeed(void)
{
    m_Session.seed++;
}

void Session_ResetCharacters(void)
{
    m_Session.paletted[0] = m_Session.paletted[1] = 1;
}

void Session_SelectCharacter(const uint8_t player, const uint8_t paletted)
{
    ASSERT(player < 2);
    m_Session.paletted[player] = paletted;
}

void Session_SwitchPalette(const uint8_t player, const uint8_t palette)
{
    m_Session.paletted[player] += palette == 0 ? 1 : -1;
}

bool Session_FlipFastTitle(void)
{
    const bool fast = m_Session.fast_title;
    m_Session.fast_title = !fast;
    return fast;
}

void Session_SetWinner(const uint8_t winner)
{
    m_Session.winner = winner;
}

void Session_AddLife(void)
{
    m_Session.lives++;
}

void Session_LoseLife(void)
{
    m_Session.lives--;
}

void Session_UseCredit(void)
{
    m_Session.credits--;
}

void Session_Continue(void)
{
    m_Session.stage--;
    m_Session.lives = 2;
}

void Session_ChangeDifficulty(const int8_t delta)
{
    m_Session.options.difficulty =
        (m_Session.options.difficulty + 4 + delta) % 4;
}

void Session_ToggleMusic(void)
{
    m_Session.options.music = m_Session.options.music == 0 ? 1 : 0;
}

void Session_MarkScoresView(const bool view)
{
    m_Session.show_scores = view;
    if (view) {
        m_Session.stage = STAGE_NONE;
    }
}

void Session_UnlockCharacters(void)
{
    m_Session.characters_unlocked = true;
}

void Session_StoreScore(const uint8_t player, const uint8_t digits[8])
{
    ASSERT(player < 2);
    memcpy(m_Session.scores[player], digits, sizeof(m_Session.scores[0]));
    memset(m_Session.scores[player ^ 1], 0, sizeof(m_Session.scores[0]));
}

void Session_ClearScores(void)
{
    memset(m_Session.scores, 0, sizeof(m_Session.scores));
}

void Session_AdvanceStage(void)
{
    m_Session.stage++;
}

void Session_FinishStory(void)
{
    m_Session.stage = STAGE_CLEAR;
}

void Session_CancelVersus(void)
{
    if (m_Session.mode >= SESSION_VERSUS_CPU) {
        m_Session.mode = SESSION_NONE;
    }
}
