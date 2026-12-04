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
#include "th07/session.h"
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

// By demo_index, the calc on which a demo fades out.
static const int32_t m_DemoFadeFrames[] = { 8100, 7020, 4620 };

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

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
    if (g_Session->run.in_practice) {
        PRACTICE_RECORD *const practice =
            &gm->records
                 .practice[g_Session->run.shot_index][g_Session->run.stage]
                          [g_Session->run.difficulty];
        Session_SetHighScore(practice->score, 0);
        practice->play_count++;
    }
}

static void M_CountPlay(GAME_MANAGER *const gm)
{
    typeof(gm->records.play_stats.counts[0]) *const counts =
        gm->records.play_stats.counts;
    const int32_t difficulty = g_Session->run.difficulty;
    const int32_t shot = g_Session->run.shot_index + 1;
    M_CountUp(&counts[difficulty].plays[0]);
    M_CountUp(&counts[6].plays[0]);
    M_CountUp(&counts[difficulty].plays[shot]);
    M_CountUp(&counts[6].plays[shot]);
    if (gm->mode.retry) {
        M_CountUp(&counts[difficulty].retries);
        M_CountUp(&counts[6].retries);
    }
    if (g_Session->run.in_practice) {
        M_CountUp(&counts[difficulty].practices);
        M_CountUp(&counts[6].practices);
    }
}

static RESULT M_NewGame(GAME_MANAGER *const gm)
{
    // The original allocates a block of random size, then fills its
    // checksum keys.
    Random_U32InRange(0xffff);
    const int32_t cherry_offset = (int32_t)Random_U32InRange(100000) + 6543;
    for (int32_t i = 0; i < 29; i++) {
        Random_U32InRange(100000);
    }
    Session_StartGame(
        cherry_offset, (uint8_t)g_Settings.lives, g_Settings.slowdown);
    MUST(Player_Register(), "player");
    if (!g_Session->run.in_replay) {
        Session_SetLives((float)g_Session->run.start_lives);
        Session_DrawChecksumKeys();
        Session_SetBombs((float)X87_Ftol(g_Player.shot_type.bombs));
    }
    M_ResetPlayArea(gm);
    gm->player_area = (PLAY_RECT) { 8.0f, 16.0f, 368.0f, 416.0f };
    Session_SetPower(0.0f);
    Session_DrawChecksumKeys();
    Session_ResetScore();
    M_LoadScoreFile(gm);
    Session_ResetRank();
    Session_ResetStats();
    Session_SetUpCherry();
    if (g_Session->run.in_replay) {
        Session_SetScoreDisabled(false);
    } else if (!g_Session->run.score_disabled) {
        M_CountPlay(gm);
    }
    return OK;
}

static RESULT M_Added(void *const arg)
{
    GAME_MANAGER *const gm = arg;
    Session_UpdateShotIndex();
    PlayTime_Restart();
    GameTime_Resume();
    if (!gm->mode.next_stage) {
        MUST(M_NewGame(gm));
    } else {
        MUST(Player_Register(), "player");
    }
    Session_StartStage(gm->mode.next_stage);
    gm->mode.paused = 0;
    if (!g_Session->run.in_replay) {
        uint8_t *const no_continues =
            gm->records.clears[g_Session->run.shot_index].no_continues;
        uint8_t *const with_continues =
            gm->records.clears[g_Session->run.shot_index].with_continues;
        const int32_t difficulty = g_Session->run.difficulty;
        if (g_Session->stats.continues_used == 0
            && no_continues[difficulty] < g_Session->run.stage - 1) {
            no_continues[difficulty] = (uint8_t)(g_Session->run.stage - 1);
        }
        if (with_continues[difficulty] < g_Session->run.stage - 1) {
            with_continues[difficulty] = (uint8_t)(g_Session->run.stage - 1);
        }
    }
    if (g_Session->run.in_practice && g_Session->run.stage != STAGE_1) {
        Session_SetPower(128.0f);
        Session_DrawChecksumKeys();
    }
    bool replay_failed = false;
    if (g_Session->run.in_replay) {
        Session_ResetRank();
        replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, gm->mode.replay_path),
            LOG_LEVEL_ERROR);
        // The draws count in generated, but the seed goes back.
        const uint16_t seed = g_Random->seed;
        Session_DrawChecksumKeys();
        Random_RestoreSeed(seed);
    }
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(Bullet_Register(), "bullets");
    MUST(Enemy_Register(), "enemies");
    MUST(Ecl_Load(), "enemy scripts");
    MUST(Effect_Register(), "effects");
    MUST(Gui_Register(), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th7_00.rpy"));
    }
    if (g_Session->run.stage == STAGE_6) {
        Sound_StopMusic();
    } else if (g_Stage->data.song_paths[0] != nullptr) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
    }
    gm->mode.in_continue_menu = false;
    gm->mode.playing = true;
    if (!gm->mode.next_stage) {
        Saves_ResetFrames();
    }
    Session_OpenStage();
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
    if (!g_Session->run.in_replay) {
        PlayTime_Add();
    }
    PlayTime_Stop();
    gm->mode.playing = false;
    Ascii_Reset();
    gm->mode.calc_dropped = false;
    gm->stage_frames = 0;
}

// Drops calcs of a slow replay so that it plays at the frame rate it was
// recorded at.
static bool M_DropsSlowPlayback(GAME_MANAGER *const gm)
{
    if (!g_Session->run.in_replay || gm->mode.replay_speed != 1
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
    if (!gm->mode.in_continue_menu && gm->mode.paused == 0
        && !g_Session->run.in_demo && !gm->mode.calc_dropped
        && Buttons_Pressed(BUTTONS_MASK_menu)) {
        gm->mode.paused = 1;
        Scene_Push(SCENE_PAUSE);
        M_ResetPlayArea(gm);
        gm->mode.pause_requested = true;
        if (g_Session->run.stage != STAGE_6 || g_Gui->frames >= 300) {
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
    if (g_Session->run.in_demo && M_RunDemo(gm)) {
        return CHAIN_STOP;
    }
    gm->mode.playing = !gm->mode.in_continue_menu && gm->mode.paused == 0;
    if (gm->mode.paused == 1 || gm->mode.paused == 2
        || gm->mode.in_continue_menu) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    if (g_Session->run.score_disabled && M_DropsSlowMode(gm)) {
        return CHAIN_STOP;
    }
    gm->stage_frames++;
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

static void M_ShowFull(const int32_t previous)
{
    if (g_Session->cherry.value >= g_Session->cherry.max
        && previous != g_Session->cherry.value) {
        Gui_ShowCherryFullPopup(
            g_Session->cherry.value - g_Session->cherry.offset);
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

ANM_DRAW GameManager_GetDrawContext(void)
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

RESULT GameManager_Register(void)
{
    Chain_InitElem(&m_CalcElem, M_Calc, &g_GameManager);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    g_GameManager.stage_frames = 0;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, &g_GameManager);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void GameManager_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Session_EndScore();
}

void GameManager_AddCherry(const int32_t amount)
{
    const int32_t previous = Session_AddCherry(amount);
    if (amount > 0 && g_Player.border_state == PLAYER_BORDER_NONE
        && Session_FillBorder(amount)) {
        Player_StartBorder();
    }
    M_ShowFull(previous);
}

void GameManager_AddCherryNoPlus(const int32_t amount)
{
    M_ShowFull(Session_AddCherry(amount));
}
