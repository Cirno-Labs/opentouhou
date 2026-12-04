#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"

#include <string.h>

static const uint8_t m_Decisive[] = { 1, 0, 0, 2, 0, 3, 5, 4, 6 };
static const uint8_t m_DemoPairings[4][2] = {
    { 3, 1 },
    { 5, 13 },
    { 7, 11 },
    { 9, 5 },
};

static const uint32_t m_DemoSeeds[] = { 600, 1000, 3200, 500 };

void Session_Init(SESSION *const session, const SETTINGS *const settings)
{
    memset(session, 0, sizeof(*session));
    session->options = *settings;
    session->cpu[1] = true;
    session->skill = 70;
}

int32_t Session_GetCharacter(const uint8_t paletted)
{
    return paletted >= 1 && paletted <= 18 ? (paletted - 1) / 2 : -1;
}

void Session_ReduceSkill(SESSION *const session, const uint8_t player)
{
    if (player == 0 && session->skill != 0) {
        session->skill--;
    }
}

void Session_BeginStory(SESSION *const session)
{
    session->demo = session->winner = session->stage = STAGE_1;
    session->cpu[0] = false;
    session->cpu[1] = true;
    session->mode = SESSION_STORY;
    session->lives = 2;
    session->show_scores = false;
    session->paletted[1] = 255;
}

RESULT Session_BeginVersus(SESSION *const session, const uint8_t choice)
{
    FAIL_IF(choice > 2, "Invalid versus mode %u", choice);
    session->cpu[0] = choice == 2;
    session->cpu[1] = choice != 1;
    session->demo = session->winner = session->stage = STAGE_1;
    session->mode = (SESSION_MODE)(0x80 + choice);
    session->show_scores = false;
    return OK;
}

RESULT Session_ChooseOpponents(SESSION *const session)
{
    const int32_t selected = Session_GetCharacter(session->paletted[0]);
    FAIL_IF(selected < 0, "Invalid story character %u", session->paletted[0]);
    FAIL_IF(
        session->options.rank < DIFFICULTY_EASY
            || session->options.rank > DIFFICULTY_LUNATIC,
        "Invalid rank");
    bool seen[7] = {};
    uint32_t seed = session->seed;
    for (size_t stage = 0; stage < 6; stage++) {
        uint8_t candidate;
        do {
            candidate = (uint8_t)(MasterRng_Next(&seed) % 7);
        } while (seen[candidate] || candidate == m_Decisive[selected]);
        seen[candidate] = true;
        session->opponents[stage] = (uint8_t)(candidate * 2 + 1);
        if (session->opponents[stage] == session->paletted[0]) {
            session->opponents[stage]++;
        }
    }
    session->opponents[6] = (uint8_t)(m_Decisive[selected] * 2 + 1);
    session->opponents[7] = session->paletted[0] == 15 ? 16 : 15;
    session->opponents[8] = session->paletted[0] == 17 ? 18 : 17;
    session->paletted[1] = session->opponents[0];
    memset(session->scores, 0, sizeof(session->scores));
    session->credits = 3;
    session->fast_title = false;
    session->skill = (uint8_t)(70 + session->options.rank * 25);
    return OK;
}

void Session_BeginDemo(SESSION *const session)
{
    session->cpu[0] = session->cpu[1] = true;
    session->demo = (uint8_t)(session->demo % 4 + 1);
    session->winner = session->stage = STAGE_1;
    session->mode = SESSION_DEMO;
    session->show_scores = false;
    memcpy(
        session->paletted, m_DemoPairings[session->demo - 1],
        sizeof(session->paletted));
    session->seed = m_DemoSeeds[session->demo - 1];
    memset(session->scores, 0, sizeof(session->scores));
}

SESSION_ROUTE Session_NextScene(SESSION *const session)
{
    if (session->mode != SESSION_STORY || session->winner != 0) {
        return SESSION_MATCH_OVER;
    }
    ASSERT(session->stage <= STAGE_ENDING);
    session->paletted[1] = session->stage == STAGE_ENDING
        ? session->opponent_tail
        : session->opponents[session->stage];
    if (session->stage == STAGE_8) {
        return SESSION_DIALOGUE;
    }
    if (session->stage == STAGE_9) {
        return SESSION_FINAL_DIALOGUE;
    }
    if (session->stage == STAGE_ENDING) {
        return SESSION_ENDING;
    }
    if (Session_GetCharacter(session->paletted[1]) >= CHARACTER_CHIYURI) {
        session->paletted[1] = 1;
    }
    return SESSION_NEXT_BATTLE;
}

void Session_Reseed(SESSION *const session, const uint32_t seed)
{
    session->seed = seed;
}

void Session_AdvanceSeed(SESSION *const session)
{
    session->seed++;
}

void Session_ResetCharacters(SESSION *const session)
{
    session->paletted[0] = session->paletted[1] = 1;
}

void Session_SwitchPalette(
    SESSION *const session, const uint8_t player, const uint8_t palette)
{
    session->paletted[player] += palette == 0 ? 1 : -1;
}

bool Session_FlipFastTitle(SESSION *const session)
{
    const bool fast = session->fast_title;
    session->fast_title = !fast;
    return fast;
}

void Session_RecordWinner(SESSION *const session, const uint8_t winner)
{
    session->winner = winner;
}

void Session_AddLife(SESSION *const session)
{
    session->lives++;
}

void Session_LoseLife(SESSION *const session)
{
    session->lives--;
}

void Session_UseCredit(SESSION *const session)
{
    session->credits--;
}

void Session_Continue(SESSION *const session)
{
    session->stage--;
    session->lives = 2;
}

void Session_ChangeRank(SESSION *const session, const int8_t delta)
{
    session->options.rank = (session->options.rank + 4 + delta) % 4;
}

void Session_ToggleMusic(SESSION *const session)
{
    session->options.music = session->options.music == 0 ? 1 : 0;
}

void Session_ShowScores(SESSION *const session, const bool view)
{
    session->show_scores = view;
    if (view) {
        session->stage = STAGE_NONE;
    }
}

void Session_AdvanceStage(SESSION *const session)
{
    session->stage++;
}

void Session_FinishStory(SESSION *const session)
{
    session->stage = STAGE_CLEAR;
}

void Session_CancelVersus(SESSION *const session)
{
    if (session->mode >= SESSION_VERSUS_CPU) {
        session->mode = SESSION_NONE;
    }
}
