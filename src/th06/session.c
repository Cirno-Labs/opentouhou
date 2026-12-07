#include "th06/session.h"

#include "th06/sound.h"

#include <string.h>

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

static const uint32_t m_ExtendScores[] = {
    10000000, 20000000, 40000000, 60000000, 1900000000,
};

static const struct {
    int32_t value;
    int32_t min;
    int32_t max;
} m_Ranks[] = {
    { 16, 12, 20 }, { 16, 10, 32 }, { 16, 10, 32 },
    { 16, 10, 32 }, { 16, 14, 18 },
};

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_StartGame(void)
{
    SESSION *const s = &m_Session;
    s->run.start_bombs = (uint8_t)s->player.bombs;
    s->run.start_lives = (uint8_t)s->player.lives;
    s->run.progress_frames = 0;
    s->score.shown = 0;
    s->score.value = 0;
    s->score.step = 0;
    s->score.high = 100000;
    s->player.power = 0;
    s->stats.continues_used = 0;
    if (s->run.stage >= STAGE_6) {
        s->run.difficulty = DIFFICULTY_EXTRA;
    }
    s->score.next_extend = s->run.difficulty < DIFFICULTY_EXTRA ? 0 : 4;
    s->player.power_item_combo = 0;
    s->rank.value = 8;
    s->player.graze_total = 0;
    s->player.point_items_total = 0;
}

void Session_ResetRank(void)
{
    SESSION *const s = &m_Session;
    s->rank.value = m_Ranks[s->run.difficulty].value;
    s->rank.min = m_Ranks[s->run.difficulty].min;
    s->rank.max = m_Ranks[s->run.difficulty].max;
    s->stats.deaths = 0;
    s->stats.bombs_used = 0;
    s->stats.spell_cards_captured = 0;
}

void Session_StartStage(void)
{
    SESSION *const s = &m_Session;
    if (s->run.stage_cleared) {
        s->score.shown = s->score.value;
        s->score.step = 0;
    }
    s->rank.sub = 0;
    s->player.point_items = 0;
    s->player.graze = 0;
    s->run.stage++;
    if (s->run.in_practice) {
        if (s->run.stage == STAGE_2) {
            s->player.power = 0x40;
        } else if (s->run.stage != STAGE_1) {
            s->player.power = 0x80;
        }
    }
}

void Session_ResumeReplay(void)
{
    SESSION *const s = &m_Session;
    while (m_ExtendScores[s->score.next_extend] <= s->score.shown) {
        s->score.next_extend++;
    }
    s->rank.min = m_Ranks[s->run.difficulty].min;
    s->rank.max = m_Ranks[s->run.difficulty].max;
}

void Session_PrepareStage(void)
{
    m_Session.score.value = 0;
    m_Session.run.game_cleared = false;
}

void Session_CountScore(void)
{
    SESSION *const s = &m_Session;
    if (s->score.value >= 1000000000) {
        s->score.value = 999999990;
    }
    if (s->score.shown == s->score.value) {
        return;
    }
    if (s->score.value < s->score.shown) {
        s->score.value = s->score.shown;
    }
    uint32_t step = (s->score.value - s->score.shown) >> 5;
    if (step >= 0x1343e) {
        step = 0x1343e;
    } else if (step < 10) {
        step = 10;
    }
    step -= step % 10;
    if (s->score.step < step) {
        s->score.step = step;
    }
    if (s->score.shown + s->score.step > s->score.value) {
        s->score.step = s->score.value - s->score.shown;
    }
    s->score.shown += s->score.step;
    if (s->score.shown >= s->score.value) {
        s->score.step = 0;
        s->score.shown = s->score.value;
    }
    if (s->score.next_extend >= 0
        && m_ExtendScores[s->score.next_extend] <= s->score.shown) {
        if (s->player.lives < 8) {
            s->player.lives++;
            Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        }
        s->score.next_extend++;
        Session_AddRank(200);
    }
    if (s->score.high < s->score.shown) {
        s->score.high = s->score.shown;
    }
}

void Session_Continue(void)
{
    SESSION *const s = &m_Session;
    s->stats.continues_used++;
    s->score.shown = s->stats.continues_used;
    s->score.step = 0;
    s->score.value = s->score.shown;
    s->player.lives = (int8_t)s->run.start_lives;
    s->player.bombs = (int8_t)s->run.start_bombs;
    s->player.graze = 0;
    s->player.point_items = 0;
    s->player.power = 0;
    s->score.next_extend = 0;
}

void Session_AddScore(const int32_t points)
{
    m_Session.score.value += (uint32_t)points;
}

void Session_ShowScore(void)
{
    m_Session.score.shown = m_Session.score.value;
}

void Session_SetHighScore(const uint32_t high)
{
    m_Session.score.high = high;
}

void Session_EndExtends(void)
{
    m_Session.score.next_extend = -1;
}

void Session_SetLives(const int8_t lives)
{
    m_Session.player.lives = lives;
}

void Session_AddLives(const int32_t lives)
{
    m_Session.player.lives = (int8_t)(m_Session.player.lives + lives);
}

void Session_LoseLife(void)
{
    m_Session.player.lives--;
}

void Session_SetBombs(const int8_t bombs)
{
    m_Session.player.bombs = bombs;
}

void Session_AddBombs(const int32_t bombs)
{
    m_Session.player.bombs = (int8_t)(m_Session.player.bombs + bombs);
}

void Session_AddBombsUsed(const int32_t bombs)
{
    m_Session.stats.bombs_used += bombs;
    m_Session.player.bombs = (int8_t)(m_Session.player.bombs - bombs);
}

void Session_SetPower(const uint16_t power)
{
    m_Session.player.power = power;
}

void Session_SetPowerItemCombo(const int8_t combo)
{
    m_Session.player.power_item_combo = combo;
}

void Session_AddPointItem(void)
{
    m_Session.player.point_items++;
    m_Session.player.point_items_total++;
}

void Session_AddGraze(void)
{
    if (m_Session.player.graze < 9999) {
        m_Session.player.graze++;
    }
    if (m_Session.player.graze_total < 999999) {
        m_Session.player.graze_total++;
    }
}

void Session_AddDeaths(const int32_t deaths)
{
    m_Session.stats.deaths += deaths;
}

void Session_AddSpellCardCapture(void)
{
    m_Session.stats.spell_cards_captured++;
}

void Session_AddProgressFrames(const int32_t frames)
{
    m_Session.run.progress_frames += frames;
}

void Session_SetRank(const int32_t rank)
{
    m_Session.rank.value = rank;
}

void Session_AddRank(const int32_t amount)
{
    SESSION *const s = &m_Session;
    s->rank.sub += amount;
    while (s->rank.sub >= 100) {
        s->rank.value++;
        s->rank.sub -= 100;
    }
    if (s->rank.value > s->rank.max) {
        s->rank.value = s->rank.max;
    }
}

void Session_SubRank(const int32_t amount)
{
    SESSION *const s = &m_Session;
    s->rank.sub -= amount;
    while (s->rank.sub < 0) {
        s->rank.value--;
        s->rank.sub += 100;
    }
    if (s->rank.value < s->rank.min) {
        s->rank.value = s->rank.min;
    }
}

void Session_SetDifficulty(const int32_t difficulty)
{
    m_Session.run.difficulty = difficulty;
}

void Session_SetCharacter(const uint8_t character)
{
    m_Session.run.character = character;
}

void Session_SetShotType(const uint8_t shot_type)
{
    m_Session.run.shot_type = shot_type;
}

void Session_SetStage(const int32_t stage)
{
    m_Session.run.stage = stage;
}

void Session_SetPracticeStage(const int32_t stage)
{
    m_Session.run.stage = stage;
    m_Session.run.last_practice_stage = stage;
}

void Session_SetRngSeed(const uint16_t seed)
{
    m_Session.run.rng_seed = seed;
}

void Session_SetPractice(const bool in_practice)
{
    m_Session.run.in_practice = in_practice;
}

void Session_SetReplay(const bool in_replay)
{
    m_Session.run.in_replay = in_replay;
}

void Session_SetDemo(const bool in_demo)
{
    m_Session.run.in_demo = in_demo;
}

void Session_SetOutOfLives(const bool out_of_lives)
{
    m_Session.run.out_of_lives = out_of_lives;
}

void Session_SetPlaying(const bool playing)
{
    m_Session.run.playing = playing;
}

void Session_SetStageFrames(const int32_t frames)
{
    m_Session.run.stage_frames = frames;
}

void Session_SetStageCleared(const bool cleared)
{
    m_Session.run.stage_cleared = cleared;
}

void Session_MarkCleared(void)
{
    m_Session.run.game_cleared = true;
}
