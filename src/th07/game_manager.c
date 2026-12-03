#include "th07/game_manager.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/bullet.h"
#include "th07/buttons.h"
#include "th07/ecl.h"
#include "th07/effect.h"
#include "th07/enemy.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/play_time.h"
#include "th07/player.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/scene.h"
#include "th07/screen_effect.h"
#include "th07/settings.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <string.h>

#define M_SHOT_COUNT 6
#define M_PHANTASM_CAPTURES 60

GAME_MANAGER g_GameManager;

#define M_CALC_PRIORITY 2
#define M_DRAW_PRIORITY 2
#define M_COUNT_MAX 999999
#define M_SCORE_MAX 999999999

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

// By demo_index, the calc on which a demo fades out.
static const int32_t m_DemoFadeFrames[] = { 8100, 7020, 4620 };

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

#define M_BORDER_PLUS 50000
#define M_MAX_LIMIT 9999990

static int32_t M_SpellCardsCaptured(void)
{
    int32_t count = 0;
    for (size_t i = 0; i < ARRAY_SIZE(g_GameManager.records.spell_cards); i++) {
        if (g_GameManager.records.spell_cards[i].captures[SCORE_ALL_SHOTS]
            > 0) {
            count++;
        }
    }
    return count;
}

static void M_SetRankForDifficulty(GAME_MANAGER *const gm)
{
    gm->rank.value = m_Ranks[gm->run.difficulty].value;
    gm->rank.min = m_Ranks[gm->run.difficulty].min;
    gm->rank.max = m_Ranks[gm->run.difficulty].max;
}

static void M_CountUp(int32_t *const count)
{
    if (*count < M_COUNT_MAX) {
        *count = *count + 1;
    }
}

static void M_ResetPlayArea(GAME_MANAGER *const gm)
{
    gm->play_area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
}

// Saves score.dat, then reads the high score and the records of the game
// from it. A practice takes its high score from the practice scores.
static void M_LoadScoreFile(GAME_MANAGER *const gm)
{
    Saves_SaveScore();
    Saves_LoadGameRecords();
    if (gm->mode.in_practice) {
        PRACTICE_RECORD *const practice =
            &gm->records.practice[gm->run.shot_index][gm->run.stage]
                                 [gm->run.difficulty];
        gm->score.high = practice->score;
        practice->play_count++;
        gm->score.high_continues = 0;
    }
}

static void M_SetUpCherry(GAME_MANAGER *const gm)
{
    const int32_t difficulty = gm->run.difficulty;
    if (!gm->mode.in_practice) {
        if (difficulty >= 0 && difficulty < DIFFICULTY_COUNT) {
            gm->cherry.max = gm->cherry.offset + m_CherryMaxes[difficulty];
        }
        if (difficulty >= DIFFICULTY_EXTRA && difficulty < DIFFICULTY_COUNT) {
            gm->cherry.value = gm->cherry.offset
                + m_ExtraCherries[difficulty - DIFFICULTY_EXTRA];
        }
        return;
    }
    if (difficulty >= 0 && difficulty < DIFFICULTY_EXTRA) {
        gm->cherry.max = gm->cherry.offset + m_CherryMaxes[difficulty];
    }
    const int32_t stage = gm->run.stage + 1;
    if (stage >= STAGE_2 && stage <= STAGE_6) {
        gm->cherry.max += m_PracticeCherryRaises[stage];
        gm->cherry.value = gm->cherry.max;
    }
}

static void M_CountPlay(GAME_MANAGER *const gm)
{
    typeof(gm->records.play_stats.counts[0]) *const counts =
        gm->records.play_stats.counts;
    const int32_t difficulty = gm->run.difficulty;
    const int32_t shot = gm->run.shot_index + 1;
    M_CountUp(&counts[difficulty].plays[0]);
    M_CountUp(&counts[6].plays[0]);
    M_CountUp(&counts[difficulty].plays[shot]);
    M_CountUp(&counts[6].plays[shot]);
    if (Scene_GetRequested() == SCENE_RETRY) {
        M_CountUp(&counts[difficulty].retries);
        M_CountUp(&counts[6].retries);
    }
    if (gm->mode.in_practice) {
        M_CountUp(&counts[difficulty].practices);
        M_CountUp(&counts[6].practices);
    }
}

static RESULT M_NewGame(GAME_MANAGER *const gm)
{
    // The original allocates a block of random size, then fills its
    // checksum keys.
    Random_U32InRange(0xffff);
    gm->cherry.offset = (int32_t)Random_U32InRange(100000) + 6543;
    for (int32_t i = 0; i < 29; i++) {
        Random_U32InRange(100000);
    }
    gm->run.start_lives = (uint8_t)g_Settings.lives;
    gm->run.score_disabled = g_Settings.slowdown;
    gm->player.power_item_combo = 0;
    gm->cherry.value = gm->cherry.offset;
    gm->cherry.plus = gm->cherry.offset;
    if (gm->run.difficulty >= DIFFICULTY_EXTRA) {
        gm->run.start_lives = 2;
    }
    if (gm->mode.in_practice) {
        gm->run.start_lives = 8;
    }
    MUST(Player_Register(), "player");
    if (!gm->mode.in_replay) {
        gm->player.lives = (float)gm->run.start_lives;
        GameManager_DrawChecksumKeys();
        gm->player.bombs = (float)X87_Ftol(g_Player.shot_type.bombs);
    }
    M_ResetPlayArea(gm);
    gm->player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
    gm->player.power = 0.0f;
    GameManager_DrawChecksumKeys();
    gm->run.progress_frames = 0;
    gm->score.shown = 0;
    gm->score.value = 0;
    gm->score.step = 0;
    gm->score.high = 100000;
    gm->stats.continues_used = 0;
    gm->player.graze_total = 0;
    gm->player.point_items_total = 0;
    if (gm->run.difficulty < DIFFICULTY_EXTRA) {
        gm->player.next_extend_items = 50;
    } else {
        gm->player.next_extend_items = 200;
        gm->run.score_disabled = false;
    }
    gm->player.extends = 0;
    M_LoadScoreFile(gm);
    M_SetRankForDifficulty(gm);
    gm->stats.deaths = 0.0f;
    GameManager_DrawChecksumKeys();
    gm->stats.bombs_used = 0.0f;
    GameManager_DrawChecksumKeys();
    gm->stats.spell_cards_captured = 0;
    M_SetUpCherry(gm);
    if (gm->mode.in_replay) {
        gm->run.score_disabled = false;
    } else if (!gm->run.score_disabled) {
        M_CountPlay(gm);
    }
    return OK;
}

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    gm->run.shot_index = (uint8_t)(gm->run.character * 2 + gm->run.shot_type);
    PlayTime_Restart();
    GameTime_Resume();
    if (Scene_GetRequested() != SCENE_NEXT_STAGE) {
        MUST(M_NewGame(gm));
    } else {
        gm->score.shown = gm->score.value;
        gm->score.step = 0;
        MUST(Player_Register(), "player");
    }
    gm->rank.sub = 0;
    gm->player.point_items = 0;
    gm->player.graze = 0;
    gm->mode.paused = 0;
    gm->run.stage++;
    if (!gm->mode.in_replay) {
        uint8_t *const no_continues =
            gm->records.clears[gm->run.shot_index].no_continues;
        uint8_t *const with_continues =
            gm->records.clears[gm->run.shot_index].with_continues;
        const int32_t difficulty = gm->run.difficulty;
        if (gm->stats.continues_used == 0
            && no_continues[difficulty] < gm->run.stage - 1) {
            no_continues[difficulty] = (uint8_t)(gm->run.stage - 1);
        }
        if (with_continues[difficulty] < gm->run.stage - 1) {
            with_continues[difficulty] = (uint8_t)(gm->run.stage - 1);
        }
    }
    if (gm->mode.in_practice && gm->run.stage != STAGE_1) {
        gm->player.power = 128.0f;
        GameManager_DrawChecksumKeys();
    }
    bool replay_failed = false;
    if (gm->mode.in_replay) {
        M_SetRankForDifficulty(gm);
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, gm->mode.replay_path),
            LOG_LEVEL_ERROR);
        // The draws count in generated, but the seed goes back.
        const uint16_t seed = g_Random->seed;
        GameManager_DrawChecksumKeys();
        Random_RestoreSeed(seed);
    }
    gm->run.rng_seed = g_Random->seed;
    MUST(Stage_Register(), "stage background");
    MUST(Bullet_Register(), "bullets");
    MUST(Enemy_Register(), "enemies");
    MUST(Ecl_Load(), "enemy scripts");
    MUST(Effect_Register(), "effects");
    MUST(Gui_Register(), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!gm->mode.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th7_00.rpy"));
    }
    if (gm->run.stage == STAGE_6) {
        Sound_StopMusic();
    } else if (g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    gm->mode.in_continue_menu = false;
    gm->mode.playing = true;
    if (Scene_GetRequested() != SCENE_NEXT_STAGE) {
        Saves_ResetFrames();
    }
    gm->score.value = 0;
    gm->mode.game_cleared = false;
    Ascii_Reset();
    gm->mode.calc_dropped = false;
    if (replay_failed) {
        Scene_Request(SCENE_TITLE);
    }
    return OK;
}

static void M_Deleted(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    Sound_StopMusic();
    Stage_Remove();
    Bullet_Remove();
    Player_Remove();
    Enemy_Remove();
    Ecl_Free();
    Effect_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    Replay_EndStage();
    if (!gm->mode.in_replay) {
        PlayTime_Add();
    }
    PlayTime_Stop();
    gm->mode.playing = false;
    Ascii_Reset();
    gm->mode.calc_dropped = false;
    gm->run.stage_frames = 0;
}

// Drops calcs of a slow replay so that it plays at the frame rate it was
// recorded at.
static bool M_DropsSlowPlayback(GAME_MANAGER *const gm)
{
    if (!gm->mode.in_replay || gm->mode.replay_speed != 1
        || Gui_IsMsgRunning()) {
        return false;
    }
    gm->mode.drop_frames++;
    const int16_t fps = gm->mode.replay_fps;
    const uint32_t frames = gm->mode.drop_frames;
    return (fps < 20 && frames % 3 != 0)
        || (fps >= 20 && fps < 30 && frames % 2 != 0)
        || (fps >= 30 && fps < 40 && frames % 3 == 0)
        || (fps >= 40 && fps < 50 && frames % 6 == 0);
}

// Returns whether the demo ended.
static bool M_RunDemo(GAME_MANAGER *const gm)
{
    if (Buttons_Pressed(BUTTONS_MASK_any)) {
        Scene_Request(SCENE_TITLE);
    }
    gm->mode.demo_frames++;
    if (gm->mode.demo_index >= ARRAY_SIZE(m_DemoFadeFrames)) {
        return false;
    }
    const int32_t fade = m_DemoFadeFrames[gm->mode.demo_index];
    if (gm->mode.demo_frames == fade) {
        ScreenEffect_FadeOut(120, 0);
        Sound_FadeOutMusic(3.0f);
    }
    if (gm->mode.demo_frames >= fade + 120) {
        Scene_Request(SCENE_TITLE);
        return true;
    }
    return false;
}

static void M_CountScore(GAME_MANAGER *const gm)
{
    if (gm->score.value >= 1000000000) {
        gm->score.value = M_SCORE_MAX;
    }
    if (gm->score.shown == gm->score.value) {
        return;
    }
    if (gm->score.value < gm->score.shown) {
        gm->score.value = gm->score.shown;
    }
    uint32_t step = (gm->score.value - gm->score.shown) >> 5;
    if (step >= 0x8d55e) {
        step = 0x8d55e;
    } else if (step == 0) {
        step = 1;
    }
    if (gm->score.step < step) {
        gm->score.step = step;
    }
    if (gm->score.shown + gm->score.step > gm->score.value) {
        gm->score.step = gm->score.value - gm->score.shown;
    }
    gm->score.shown += gm->score.step;
    if (gm->score.shown >= gm->score.value) {
        gm->score.step = 0;
        gm->score.shown = gm->score.value;
    }
    if (gm->score.high < gm->score.shown) {
        gm->score.high = gm->score.shown;
        gm->score.high_continues = gm->stats.continues_used;
    }
}

// Drops calcs in slow mode, more of them the more bullets show.
static bool M_DropsSlowMode(GAME_MANAGER *const gm)
{
    gm->mode.calc_dropped = false;
    gm->mode.drop_frames++;
    const int32_t bullets = Bullet_Count();
    const uint32_t frames = gm->mode.drop_frames;
    if ((bullets >= 320 && frames % 3 == 0)
        || (bullets < 320 && bullets >= 224 && frames % 4 == 0)
        || (bullets < 224 && bullets >= 128 && frames % 5 == 0)) {
        gm->mode.calc_dropped = true;
        return true;
    }
    if (bullets < 128) {
        gm->mode.drop_frames = 0;
    }
    return false;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (!gm->mode.in_continue_menu && gm->mode.paused == 0 && !gm->mode.in_demo
        && !gm->mode.calc_dropped && Buttons_Pressed(BUTTONS_MASK_menu)) {
        gm->mode.paused = 1;
        M_ResetPlayArea(gm);
        gm->mode.pause_requested = true;
        if (gm->run.stage != STAGE_6 || g_Gui->frames >= 300) {
            Sound_PauseMusic();
        }
        Sound_Queue(SOUND_PAUSE);
        PlayTime_Add();
    }
    gm->camera.viewport = (VIEWPORT) {
        .x = (float)(uint32_t)gm->play_area.x,
        .y = (float)(uint32_t)gm->play_area.y,
        .width = (float)(uint32_t)gm->play_area.width,
        .height = (float)(uint32_t)gm->play_area.height,
        .min_z = 0.0f,
        .max_z = 1.0f,
    };
    if (M_DropsSlowPlayback(gm)) {
        return CHAIN_STOP;
    }
    if (gm->mode.in_demo && M_RunDemo(gm)) {
        return CHAIN_STOP;
    }
    gm->mode.playing = !gm->mode.in_continue_menu && gm->mode.paused == 0;
    if (gm->mode.paused == 1 || gm->mode.paused == 2
        || gm->mode.in_continue_menu) {
        return CHAIN_STOP;
    }
    M_CountScore(gm);
    if (gm->run.score_disabled && M_DropsSlowMode(gm)) {
        return CHAIN_STOP;
    }
    gm->run.stage_frames++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    if (gm->mode.paused != 0) {
        gm->mode.paused = 2;
    }
    return CHAIN_CONTINUE;
}

// Returns the cherry before the add.
static int32_t M_Add(const int32_t amount)
{
    const int32_t previous = g_GameManager.cherry.value;
    g_GameManager.cherry.value += amount;
    if (g_GameManager.cherry.value > g_GameManager.cherry.max) {
        g_GameManager.cherry.value = g_GameManager.cherry.max;
    }
    return previous;
}

static void M_ShowFull(const int32_t previous)
{
    if (g_GameManager.cherry.value >= g_GameManager.cherry.max
        && previous != g_GameManager.cherry.value) {
        Gui_ShowCherryFullPopup(
            g_GameManager.cherry.value - g_GameManager.cherry.offset);
    }
}

void GameManager_Reset(GAME_MANAGER *const gm)
{
    memset(gm, 0, sizeof(*gm));
    gm->play_area = (PLAY_RECT) { 32.0f, 16.0f, 384.0f, 448.0f };
    gm->mode.demo_index = 2;
    gm->mode.replay_fps = 60;
    gm->records.phantasm_was_open = true;
}

bool GameManager_IsInPlayArea(
    const float x, const float y, const float width, const float height)
{
    // Negated comparisons keep a NaN coordinate inside, as in the original.
    return !(x + width / 2.0f < 0.0f) && !(x - width / 2.0f > 384.0f)
        && !(y + height / 2.0f < 0.0f) && !(y - height / 2.0f > 448.0f);
}

ANM_DRAW GameManager_PlayAreaDraw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view =
        Anm_GetScreenView(g_GameManager.camera.viewport, ANM_VIEW_PLAY_AREA);
    draw.interpolate = true;
    return draw;
}

bool GameManager_IsExtraUnlocked(const int32_t shot)
{
    const uint8_t *const cleared =
        g_GameManager.records.clears[shot].no_continues;
    return cleared[0] == 99 || cleared[1] == 99 || cleared[2] == 99
        || cleared[3] == 99;
}

bool GameManager_IsAnyExtraUnlocked(void)
{
    for (int32_t shot = 0; shot < M_SHOT_COUNT; shot++) {
        if (GameManager_IsExtraUnlocked(shot)) {
            return true;
        }
    }
    return false;
}

bool GameManager_IsPhantasmUnlocked(const int32_t shot)
{
    uint8_t *const cleared = g_GameManager.records.clears[shot].no_continues;
    if (M_SpellCardsCaptured() >= M_PHANTASM_CAPTURES && cleared[4] == 99) {
        cleared[5] = 99;
    }
    return cleared[5] == 99;
}

bool GameManager_IsAnyPhantasmUnlocked(void)
{
    if (M_SpellCardsCaptured() >= M_PHANTASM_CAPTURES) {
        for (int32_t shot = 0; shot < M_SHOT_COUNT; shot++) {
            uint8_t *const cleared =
                g_GameManager.records.clears[shot].no_continues;
            if (cleared[4] == 99) {
                cleared[5] = 99;
            }
        }
    }
    for (int32_t shot = 0; shot < M_SHOT_COUNT; shot++) {
        if (g_GameManager.records.clears[shot].no_continues[5] == 99) {
            return true;
        }
    }
    return false;
}

void GameManager_AddScore(const int32_t points)
{
    g_GameManager.score.value += (uint32_t)(points / 10);
}

void GameManager_DrawChecksumKeys(void)
{
    Random_U32InRange(100000);
    Random_U32InRange(100000);
}

void GameManager_DrawLifeChecksumKeys(void)
{
    for (int32_t i = 0; i < 5; i++) {
        Random_U32InRange(100000);
    }
    for (int32_t i = 0; i < 3; i++) {
        Random_F32();
    }
}

void GameManager_AddLives(const int32_t lives)
{
    g_GameManager.player.lives += (float)lives;
    GameManager_DrawChecksumKeys();
}

void GameManager_AddBombs(const int32_t bombs)
{
    g_GameManager.player.bombs += (float)bombs;
    GameManager_DrawChecksumKeys();
}

void GameManager_AddPower(const int32_t power)
{
    g_GameManager.player.power += (float)power;
    GameManager_DrawChecksumKeys();
}

void GameManager_AddDeaths(const int32_t deaths)
{
    g_GameManager.stats.deaths += (float)deaths;
    GameManager_DrawChecksumKeys();
}

void GameManager_AddBombsUsed(const int32_t bombs)
{
    g_GameManager.stats.bombs_used += (float)bombs;
    GameManager_DrawChecksumKeys();
}

void GameManager_AddRank(const int32_t amount)
{
    g_GameManager.rank.sub += amount;
    while (g_GameManager.rank.sub >= 100) {
        g_GameManager.rank.value++;
        g_GameManager.rank.sub -= 100;
    }
    if (g_GameManager.rank.value > g_GameManager.rank.max) {
        g_GameManager.rank.value = g_GameManager.rank.max;
    }
}

void GameManager_SubRank(const int32_t amount)
{
    g_GameManager.rank.sub -= amount;
    while (g_GameManager.rank.sub < 0) {
        g_GameManager.rank.value--;
        g_GameManager.rank.sub += 100;
    }
    if (g_GameManager.rank.value < g_GameManager.rank.min) {
        g_GameManager.rank.value = g_GameManager.rank.min;
    }
}

RESULT GameManager_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Calc, &g_GameManager);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    g_GameManager.run.stage_frames = 0;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &g_GameManager);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    if (g_GameManager.score.value >= 1000000000) {
        g_GameManager.score.value = M_SCORE_MAX;
    }
    g_GameManager.score.shown = g_GameManager.score.value;
}

void GameManager_AddCherry(const int32_t amount)
{
    const int32_t previous = M_Add(amount);
    if (amount > 0 && g_Player.border_state == PLAYER_BORDER_NONE) {
        const int32_t full = g_GameManager.cherry.offset + M_BORDER_PLUS;
        g_GameManager.cherry.plus += amount;
        if (g_GameManager.cherry.plus >= full) {
            g_GameManager.cherry.plus = full;
            Player_StartBorder();
        }
    }
    M_ShowFull(previous);
}

void GameManager_AddCherryNoPlus(const int32_t amount)
{
    M_ShowFull(M_Add(amount));
}

void GameManager_AddCherryQuiet(const int32_t amount)
{
    M_Add(amount);
}

void GameManager_RaiseCherryMax(const int32_t amount)
{
    const int32_t limit = g_GameManager.cherry.offset + M_MAX_LIMIT;
    g_GameManager.cherry.max += amount;
    if (g_GameManager.cherry.max >= limit) {
        g_GameManager.cherry.max = limit;
    }
}

void GameManager_SubCherry(const int32_t amount)
{
    if (g_GameManager.cherry.value - g_GameManager.cherry.offset >= amount) {
        g_GameManager.cherry.value -= amount;
    } else {
        g_GameManager.cherry.value = g_GameManager.cherry.offset;
    }
}
