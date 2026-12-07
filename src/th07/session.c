#include "th07/session.h"

#include "stg/random.h"

#include <string.h>

#define M_SCORE_MAX 999999999
#define M_BORDER_PLUS 50000
#define M_MAX_LIMIT 9999990

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

static const struct {
    int32_t value;
    int32_t min;
    int32_t max;
} m_Ranks[] = {
    { 16, 12, 20 }, { 16, 10, 32 }, { 16, 10, 32 },
    { 16, 10, 32 }, { 16, 15, 16 }, { 16, 15, 16 },
};

// By difficulty, from Easy to Phantasm, then by stage in a practice.
static const int32_t m_CherryMaxes[] = {
    200000, 200000, 250000, 300000, 400000, 400000,
};

static const int32_t m_ExtraCherries[] = { 200000, 300000 };
static const int32_t m_PracticeCherryRaises[] = {
    0, 0, 0, 50000, 100000, 150000, 200000,
};

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_StartGame(
    const int32_t cherry_offset, const uint8_t lives, const bool slowdown)
{
    SESSION *const s = &m_Session;
    s->cherry.offset = cherry_offset;
    s->run.start_lives = lives;
    s->run.score_disabled = slowdown;
    s->player.power_item_combo = 0;
    s->cherry.value = s->cherry.offset;
    s->cherry.plus = s->cherry.offset;
    if (s->run.difficulty >= DIFFICULTY_EXTRA) {
        s->run.start_lives = 2;
    }
    if (s->run.in_practice) {
        s->run.start_lives = 8;
    }
}

void Session_ResetScore(void)
{
    SESSION *const s = &m_Session;
    s->run.progress_frames = 0;
    s->score.shown = 0;
    s->score.value = 0;
    s->score.step = 0;
    s->score.high = 100000;
    s->stats.continues_used = 0;
    s->player.graze_total = 0;
    s->player.point_items_total = 0;
    if (s->run.difficulty < DIFFICULTY_EXTRA) {
        s->player.next_extend_items = 50;
    } else {
        s->player.next_extend_items = 200;
        s->run.score_disabled = false;
    }
    s->player.extends = 0;
}

void Session_ResetRank(void)
{
    SESSION *const s = &m_Session;
    s->rank.value = m_Ranks[s->run.difficulty].value;
    s->rank.min = m_Ranks[s->run.difficulty].min;
    s->rank.max = m_Ranks[s->run.difficulty].max;
}

void Session_ResetStats(void)
{
    m_Session.stats.deaths = 0.0f;
    Session_DrawChecksumKeys();
    m_Session.stats.bombs_used = 0.0f;
    Session_DrawChecksumKeys();
    m_Session.stats.spell_cards_captured = 0;
}

void Session_SetUpCherry(void)
{
    SESSION *const s = &m_Session;
    const int32_t difficulty = s->run.difficulty;
    if (!s->run.in_practice) {
        if (difficulty >= 0 && difficulty < DIFFICULTY_COUNT) {
            s->cherry.max = s->cherry.offset + m_CherryMaxes[difficulty];
        }
        if (difficulty >= DIFFICULTY_EXTRA && difficulty < DIFFICULTY_COUNT) {
            s->cherry.value = s->cherry.offset
                + m_ExtraCherries[difficulty - DIFFICULTY_EXTRA];
        }
        return;
    }
    if (difficulty >= 0 && difficulty < DIFFICULTY_EXTRA) {
        s->cherry.max = s->cherry.offset + m_CherryMaxes[difficulty];
    }
    const int32_t stage = s->run.stage + 1;
    if (stage >= STAGE_2 && stage <= STAGE_6) {
        s->cherry.max += m_PracticeCherryRaises[stage];
        s->cherry.value = s->cherry.max;
    }
}

void Session_UpdateShotIndex(void)
{
    m_Session.run.shot_index =
        (uint8_t)(m_Session.run.character * 2 + m_Session.run.shot_type);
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
        s->score.value = M_SCORE_MAX;
    }
    if (s->score.shown == s->score.value) {
        return;
    }
    if (s->score.value < s->score.shown) {
        s->score.value = s->score.shown;
    }
    uint32_t step = (s->score.value - s->score.shown) >> 5;
    if (step >= 0x8d55e) {
        step = 0x8d55e;
    } else if (step == 0) {
        step = 1;
    }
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
    if (s->score.high < s->score.shown) {
        s->score.high = s->score.shown;
        s->score.high_continues = s->stats.continues_used;
    }
}

void Session_EndScore(void)
{
    if (m_Session.score.value >= 1000000000) {
        m_Session.score.value = M_SCORE_MAX;
    }
    m_Session.score.shown = m_Session.score.value;
}

void Session_Continue(const float bombs)
{
    SESSION *const s = &m_Session;
    s->stats.continues_used++;
    s->score.shown = s->stats.continues_used;
    s->score.step = 0;
    s->score.value = s->score.shown;
    s->player.lives = (float)s->run.start_lives;
    Session_DrawChecksumKeys();
    s->player.bombs = bombs;
    s->player.graze = 0;
    s->player.point_items = 0;
    s->player.point_items_total = 0;
    s->player.power = 0.0f;
    Session_DrawChecksumKeys();
    s->player.extends = 0;
    s->player.next_extend_items = 50;
    s->cherry.value = s->cherry.offset;
}

void Session_AddScore(const int32_t points)
{
    m_Session.score.value += (uint32_t)(points / 10);
}

void Session_ShowScore(void)
{
    m_Session.score.shown = m_Session.score.value;
}

void Session_SetHighScore(const uint32_t high, const uint8_t continues)
{
    m_Session.score.high = high;
    m_Session.score.high_continues = continues;
}

void Session_AddLives(const int32_t lives)
{
    m_Session.player.lives += (float)lives;
    Session_DrawChecksumKeys();
}

void Session_AddBombs(const int32_t bombs)
{
    m_Session.player.bombs += (float)bombs;
    Session_DrawChecksumKeys();
}

void Session_AddPower(const int32_t power)
{
    m_Session.player.power += (float)power;
    Session_DrawChecksumKeys();
}

void Session_AddDeaths(const int32_t deaths)
{
    m_Session.stats.deaths += (float)deaths;
    Session_DrawChecksumKeys();
}

void Session_AddBombsUsed(const int32_t bombs)
{
    m_Session.stats.bombs_used += (float)bombs;
    Session_DrawChecksumKeys();
}

void Session_SetLives(const float lives)
{
    m_Session.player.lives = lives;
}

void Session_SetBombs(const float bombs)
{
    m_Session.player.bombs = bombs;
}

void Session_SetPower(const float power)
{
    m_Session.player.power = power;
}

void Session_DrawChecksumKeys(void)
{
    Random_U32InRange(100000);
    Random_U32InRange(100000);
}

void Session_DrawLifeChecksumKeys(void)
{
    for (int32_t i = 0; i < 5; i++) {
        Random_U32InRange(100000);
    }
    for (int32_t i = 0; i < 3; i++) {
        Random_F32();
    }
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

void Session_SetNextExtend(const int32_t items)
{
    m_Session.player.next_extend_items = items;
}

void Session_AddExtend(void)
{
    m_Session.player.extends++;
}

void Session_EndExtends(void)
{
    m_Session.player.extends = -1;
}

void Session_AddSpellCardCapture(void)
{
    m_Session.stats.spell_cards_captured++;
}

void Session_AddProgressFrames(const int32_t frames)
{
    m_Session.run.progress_frames += frames;
}

int32_t Session_AddCherry(const int32_t amount)
{
    const int32_t previous = m_Session.cherry.value;
    m_Session.cherry.value += amount;
    if (m_Session.cherry.value > m_Session.cherry.max) {
        m_Session.cherry.value = m_Session.cherry.max;
    }
    return previous;
}

bool Session_FillBorder(const int32_t amount)
{
    const int32_t full = m_Session.cherry.offset + M_BORDER_PLUS;
    m_Session.cherry.plus += amount;
    if (m_Session.cherry.plus < full) {
        return false;
    }
    m_Session.cherry.plus = full;
    return true;
}

void Session_RaiseCherryMax(const int32_t amount)
{
    const int32_t limit = m_Session.cherry.offset + M_MAX_LIMIT;
    m_Session.cherry.max += amount;
    if (m_Session.cherry.max >= limit) {
        m_Session.cherry.max = limit;
    }
}

void Session_SubCherry(const int32_t amount)
{
    if (m_Session.cherry.value - m_Session.cherry.offset >= amount) {
        m_Session.cherry.value -= amount;
    } else {
        m_Session.cherry.value = m_Session.cherry.offset;
    }
}

void Session_LoseCherry(const int32_t amount)
{
    m_Session.cherry.value -= amount;
}

void Session_SetBorder(const int32_t plus)
{
    m_Session.cherry.plus = plus + m_Session.cherry.offset;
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

void Session_SetShotIndex(const uint8_t shot_index)
{
    m_Session.run.shot_index = shot_index;
}

void Session_SetStage(const int32_t stage)
{
    m_Session.run.stage = stage;
}

void Session_SetRngSeed(const uint16_t seed)
{
    m_Session.run.rng_seed = seed;
}

void Session_SetScoreDisabled(const bool disabled)
{
    m_Session.run.score_disabled = disabled;
}

void Session_SetMaxContinues(const int32_t continues)
{
    m_Session.run.max_continues = continues;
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

void Session_SetRetried(const bool retried)
{
    m_Session.run.retried = retried;
}

void Session_MarkCleared(void)
{
    m_Session.run.game_cleared = true;
}

void Session_SetBoss(const bool boss)
{
    m_Session.fight.boss = boss;
}

void Session_SetSpellCard(const bool spell_card)
{
    m_Session.fight.spell_card = spell_card;
}
