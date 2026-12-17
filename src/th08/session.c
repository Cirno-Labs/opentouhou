#include "th08/session.h"

#include "stg/random.h"

#include <string.h>

#define M_SCORE_MAX 999999999
// Sets the time orb quota from Extra on. The original reads past the end
// of its quota table into the rank table, whose first value this is.
#define M_EXTRA_TIME_ORBS_NEEDED 10

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

static const struct {
    int32_t value;
    int32_t min;
    int32_t max;
} m_Ranks[] = {
    { 10, 8, 16 }, { 10, 8, 16 },  { 8, 8, 12 },
    { 8, 8, 12 },  { 16, 15, 16 }, { 16, 15, 16 },
};

// By stage slot, then by difficulty from Easy to Lunatic.
static const int32_t m_TimeOrbsNeeded[STAGE_COUNT][4] = {
    { 2000, 2500, 2700, 3000 },
    { 6500, 7200, 7200, 7200 },
    { 7500, 8500, 8800, 8800 },
    { 9999, 9999, 9999, 9999 },
    { 7500, 8500, 8500, 8500 },
    { 9999, 9999, 9999, 9999 },
    { 0, 0, 0, 0 },
    { 0, 0, 0, 0 },
    { 0, 0, 0, 0 },
};

// By difficulty, from Easy to Extra.
static const int32_t m_MaxPointValues[] = {
    60000, 100000, 200000, 300000, 300000,
};

// The slot that follows stage 3, by shot type.
static const int32_t m_FourthStages[SHOT_TYPE_COUNT] = {
    STAGE_4B, STAGE_4A, STAGE_4A, STAGE_4B, STAGE_4B, STAGE_4B,
    STAGE_4A, STAGE_4A, STAGE_4A, STAGE_4A, STAGE_4B, STAGE_4B,
};

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_StartGame(const uint8_t lives, const bool slowdown)
{
    SESSION *const s = &m_Session;
    s->run.start_lives = lives;
    s->run.score_disabled = slowdown;
    s->player.power_item_combo = 0;
    s->gauge.value = 0;
    s->night.clock = s->run.stage == STAGE_EXTRA ? 6 : 0;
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
    if (s->run.difficulty >= DIFFICULTY_EXTRA || s->run.in_practice
        || s->run.in_spell_card_practice) {
        s->run.score_disabled = false;
    }
    if (s->run.difficulty >= 0 && s->run.difficulty <= DIFFICULTY_EXTRA) {
        s->player.max_point_value = m_MaxPointValues[s->run.difficulty];
    }
    s->player.extends = 0;
    if (s->run.difficulty < DIFFICULTY_EXTRA) {
        s->player.next_extend_items = 100;
    } else {
        s->player.next_extend_items = 200;
    }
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
    m_Session.stats.stage_deaths = 0.0f;
    Session_DrawChecksumKeys();
    m_Session.stats.bombs_used = 0.0f;
    m_Session.stats.stage_bombs_used = 0.0f;
    Session_DrawChecksumKeys();
    m_Session.stats.spell_cards_captured = 0;
}

void Session_ResetStageStats(void)
{
    m_Session.stats.stage_deaths = 0.0f;
    Session_DrawChecksumKeys();
    m_Session.stats.stage_bombs_used = 0.0f;
    Session_DrawChecksumKeys();
}

void Session_SetUpGauge(void)
{
    SESSION *const s = &m_Session;
    s->gauge.min = -10000;
    s->gauge.low1 = -8000;
    s->gauge.low2 = -2000;
    s->gauge.max = 10000;
    s->gauge.high1 = 8000;
    s->gauge.high2 = 2000;
    if (s->run.character == SHOT_TYPE_GHOST_TEAM) {
        s->gauge.min = -5000;
        s->gauge.low1 = -3000;
        s->gauge.low2 = -2000;
    } else if (s->run.character == SHOT_TYPE_YOUMU) {
        s->gauge.min = -5000;
        s->gauge.low1 = -3000;
        s->gauge.low2 = -2000;
        s->gauge.max = 5000;
        s->gauge.high1 = 3000;
        s->gauge.high2 = 2000;
    } else if (Session_IsSoloHuman()) {
        s->gauge.max = 2000;
        s->gauge.high1 = 8000;
        s->gauge.high2 = 2001;
    } else if (Session_IsSoloYoukai()) {
        s->gauge.min = -2000;
        s->gauge.low1 = -8000;
        s->gauge.low2 = -2001;
    }
}

void Session_UpdateShotIndex(void)
{
    m_Session.run.shot_index =
        (uint8_t)(m_Session.run.character + m_Session.run.shot_type);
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
    s->gauge.frames = 0;
    s->gauge.low_frames = 0;
    s->gauge.high_frames = 0;
    s->fight.last_spell = SESSION_LAST_SPELL_NONE;
    s->fight.boss_hit_anywhere = false;
    s->night.time_orbs = 0;
    s->night.time_orbs_collected = 0;
    s->night.time_orbs_needed = 0;
    if (s->run.in_spell_card_practice) {
        return;
    }
    if (s->run.difficulty >= DIFFICULTY_EXTRA) {
        s->night.time_orbs_needed = M_EXTRA_TIME_ORBS_NEEDED;
    } else if (s->run.stage >= 0 && s->run.stage < STAGE_COUNT) {
        const int32_t *const quotas = m_TimeOrbsNeeded[s->run.stage];
        s->night.time_orbs_needed = quotas[s->run.difficulty];
    }
}

void Session_PrepareStage(void)
{
    m_Session.score.value = 0;
    m_Session.run.game_cleared = false;
}

void Session_AdvanceStage(void)
{
    SESSION *const s = &m_Session;
    switch (s->run.stage) {
    case STAGE_1:
        s->run.stage = STAGE_2;
        break;
    case STAGE_2:
        s->run.stage = STAGE_3;
        break;
    case STAGE_3:
        if (s->run.character < SHOT_TYPE_COUNT) {
            s->run.stage = m_FourthStages[s->run.character];
        }
        break;
    case STAGE_4A:
    case STAGE_4B:
        s->run.stage = STAGE_5;
        break;
    case STAGE_5:
        s->run.stage = s->run.clear_level != 0 ? STAGE_6B : STAGE_6A;
        break;
    case STAGE_6A:
        s->run.stage = STAGE_6B;
        break;
    default:
        break;
    }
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
    s->player.next_extend_items = 100;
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
    m_Session.stats.stage_deaths += (float)deaths;
    Session_DrawChecksumKeys();
}

void Session_AddBombsUsed(const int32_t bombs)
{
    m_Session.stats.bombs_used += (float)bombs;
    m_Session.stats.stage_bombs_used += (float)bombs;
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

void Session_AddGauge(const int32_t amount, const bool force)
{
    SESSION *const s = &m_Session;
    if (s->fight.bomb && !force) {
        return;
    }
    const int16_t value = (int16_t)(s->gauge.value + amount);
    if (value < s->gauge.min) {
        s->gauge.value = s->gauge.min;
    } else if (value > s->gauge.max) {
        s->gauge.value = s->gauge.max;
    } else {
        s->gauge.value = value;
    }
}

void Session_SetGauge(const int16_t value)
{
    m_Session.gauge.value = value;
}

bool Session_IsGaugeAt(const SESSION_GAUGE_LEVEL level)
{
    const int16_t value = m_Session.gauge.value;
    switch (level) {
    case SESSION_GAUGE_LOW1:
        return value <= m_Session.gauge.low1;
    case SESSION_GAUGE_LOW2:
        return value <= m_Session.gauge.low2;
    case SESSION_GAUGE_HIGH1:
        return value >= m_Session.gauge.high1;
    case SESSION_GAUGE_HIGH2:
        return value >= m_Session.gauge.high2;
    }
    return false;
}

void Session_CountGaugeFrame(void)
{
    SESSION *const s = &m_Session;
    s->gauge.frames++;
    if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
        s->gauge.low_frames++;
    } else if (Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
        s->gauge.high_frames++;
    }
}

void Session_AddTimeOrbs(int32_t amount)
{
    SESSION *const s = &m_Session;
    if (amount < 0 && s->night.time_orbs < -amount) {
        s->night.time_orbs = 0;
        return;
    }
    s->night.time_orbs += amount;
    s->night.time_orbs_collected += amount;
    Session_DrawChecksumKeys();
    if (amount > 0) {
        amount += s->night.time_orbs_collected & 1;
        s->player.max_point_value += amount / 2 * 10;
    }
}

void Session_AddClock(const int8_t amount)
{
    m_Session.night.clock = (int8_t)(m_Session.night.clock + amount);
}

int32_t Session_GetClockStep(void)
{
    switch (m_Session.run.stage) {
    case STAGE_1:
    case STAGE_2:
    case STAGE_3:
    case STAGE_4A:
    case STAGE_4B:
    case STAGE_5:
        return m_Session.night.time_orbs >= m_Session.night.time_orbs_needed
            ? 1
            : 2;
    case STAGE_6A:
    case STAGE_6B:
        return 0;
    default:
        return 4;
    }
}

bool Session_LoadWaitsForPress(const STAGE_NUMBER stage)
{
    return stage < STAGE_6A;
}

bool Session_IsSoloHuman(void)
{
    const uint8_t character = m_Session.run.character;
    return character >= SHOT_TYPE_REIMU && (character & 1) == 0;
}

bool Session_IsSoloYoukai(void)
{
    const uint8_t character = m_Session.run.character;
    return character >= SHOT_TYPE_REIMU && (character & 1) != 0;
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

void Session_AddGraze(const int32_t count)
{
    if (m_Session.player.graze < 99999) {
        m_Session.player.graze += count;
    }
    if (m_Session.player.graze_total < 999999) {
        m_Session.player.graze_total += count;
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

void Session_AddMaxPointValue(const int32_t amount)
{
    m_Session.player.max_point_value += amount;
}

void Session_AddProgressFrames(const int32_t frames)
{
    m_Session.run.progress_frames += frames;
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

void Session_SetSpellCardPractice(const bool in_spell_card_practice)
{
    m_Session.run.in_spell_card_practice = in_spell_card_practice;
}

void Session_SetPracticeSpellCard(const int16_t card)
{
    m_Session.run.practice_spell_card = card;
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

void Session_SetClearLevel(const uint8_t level)
{
    // The original keeps it in 2 bits of its state flags.
    m_Session.run.clear_level = level & 3;
}

void Session_SetBoss(const bool boss)
{
    m_Session.fight.boss = boss;
}

void Session_SetBomb(const bool bomb)
{
    m_Session.fight.bomb = bomb;
}

void Session_SetDeathbombFreeze(const bool freeze)
{
    m_Session.fight.deathbomb_freeze = freeze;
}

void Session_SetFrozen(const bool frozen)
{
    m_Session.fight.frozen = frozen;
}

void Session_SetLastSpell(const SESSION_LAST_SPELL last_spell)
{
    m_Session.fight.last_spell = last_spell;
}

void Session_SetBossHitAnywhere(const bool anywhere)
{
    m_Session.fight.boss_hit_anywhere = anywhere;
}
