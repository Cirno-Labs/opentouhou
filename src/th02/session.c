#include "th02/session.h"

#include "core/base/assert.h"
#include "core/base/hook.h"

#include <string.h>

typedef struct {
    bool extra;
    bool active;
} GAME_START;

static GAME_START m_Start;
static SESSION m_Session;

const SESSION *const g_Session = &m_Session;

static const uint8_t m_DemoStages[] = { 3, 2, 1 };
static const uint8_t m_DemoShots[] = { 0, 2, 1 };

void Session_CancelStart(void)
{
    memset(&m_Start, 0, sizeof(m_Start));
}

void Session_Init(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    Session_CancelStart();
}

SESSION_EVENTS Session_BeginStart(const bool extra)
{
    Session_CancelStart();
    m_Start.extra = extra;
    m_Start.active = true;
    return (SESSION_EVENTS) {
        .force_effect = SOUND_EFFECT_ITEM,
        .wait_frames = 20,
    };
}

SESSION_EVENTS Session_FinishStart(const SETTINGS *const settings)
{
    SESSION *const session = &m_Session;
    SESSION_EVENTS events = { .force_effect = SOUND_EFFECT_NONE };
    if (!m_Start.active) {
        return events;
    }
    session->lives = settings->lives;
    session->bombs = settings->bombs;
    session->start_lives = settings->lives;
    session->start_bombs = settings->bombs;
    session->music = settings->music;
    session->start_power = 0;
    session->score = 0;
    session->continues_used = 0;
    session->unused_3 = 0;
    session->unused_1 = 0;
    session->demo_num = 0;
    session->highest_score = 0;
    session->difficulty =
        m_Start.extra ? SESSION_EXTRA_DIFFICULTY : settings->difficulty;
    session->stage = m_Start.extra ? STAGE_EXTRA : 0;
    if (m_Start.extra) {
        session->lives = session->start_lives = 2;
        session->bombs = session->start_bombs = 1;
    }
    Session_CancelStart();
    events.save_settings = events.select_shot = true;
    return events;
}

SESSION_EVENTS Session_BeginDemo(
    const SETTINGS *const settings, const uint8_t demo)
{
    SESSION *const session = &m_Session;
    session->lives = session->start_lives = 2;
    session->bombs = session->start_bombs = 3;
    session->music = settings->music;
    session->difficulty = DIFFICULTY_NORMAL;
    session->continues_used = 0;
    session->unused_3 = 0;
    session->demo_num = (int8_t)demo;
    session->shot_type = SHOT_TYPE_MOBILITY;
    return (SESSION_EVENTS) {
        .force_effect = SOUND_EFFECT_NONE,
        .save_settings = true,
        .enter_main = true,
    };
}

void Session_ConfigureDemo(void)
{
    SESSION *const session = &m_Session;
    ASSERT(session->demo_num >= 1 && session->demo_num <= 3);
    session->stage = m_DemoStages[session->demo_num - 1];
    session->shot_type = m_DemoShots[session->demo_num - 1];
    session->frame = 18;
}

void Session_EnterMain(SESSION_ENTRY *const entry)
{
    const SESSION *const session = &m_Session;
    memset(entry, 0, sizeof(*entry));
    entry->stage = (int8_t)session->stage;
    entry->lives = (int8_t)session->start_lives;
    entry->bombs = (int8_t)session->start_bombs;
    entry->difficulty = session->difficulty;
    entry->power = (uint8_t)session->start_power;
    if (entry->power == 0) {
        entry->power = 1;
    }
}

void Session_ChooseShot(const uint8_t shot)
{
    m_Session.shot_type = shot;
}

void Session_Announce(void)
{
    Hook_Call(PROGRAM_EVENT_START, &m_Session);
}

void Session_AdvanceFrame(void)
{
    m_Session.frame = (int32_t)((uint32_t)m_Session.frame + 1u);
}

void Session_AdvanceStage(void)
{
    m_Session.stage++;
}

void Session_FinishStory(void)
{
    m_Session.stage = STAGE_ENDING;
}

void Session_Continue(void)
{
    Session_RaiseHighest(m_Session.score);
    m_Session.continues_used++;
}

void Session_Store(const int32_t score, const int8_t lives, const int8_t bombs)
{
    m_Session.score = score;
    m_Session.lives = lives;
    m_Session.bombs = bombs;
}

void Session_StorePower(const int8_t power)
{
    m_Session.start_power = power;
}

void Session_RaiseHighest(const int32_t score)
{
    if (score > m_Session.highest_score) {
        m_Session.highest_score = score;
    }
}

void Session_SetSkill(const int16_t skill)
{
    m_Session.skill = skill;
}

void Session_SetReduceEffects(const bool reduce)
{
    m_Session.reduce_effects = reduce;
}

void Session_ResetOptions(void)
{
    m_Session.unused_2 = 1;
    m_Session.reduce_effects = false;
}
