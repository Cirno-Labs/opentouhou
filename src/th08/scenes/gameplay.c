#include "th08/scenes/gameplay.h"

#include "th08/ascii.h"
#include "th08/bullet_pool.h"
#include "th08/buttons.h"
#include "th08/effect_pool.h"
#include "th08/enemy.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/scene.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/settings.h"
#include "th08/sound.h"
#include "th08/spell_card.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_HOLD_PRIORITY 5

static GAMEPLAY m_Gameplay;
static CHAIN_ELEM m_HoldElem;
static bool m_DemoLeft; // set in the calc that leaves a demo

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

// Holds the music room's piece of the song that each stage starts with.
static const int32_t m_StageBgms[STAGE_COUNT] = {
    1, 3, 5, 7, 7, 10, 12, 12, 16,
};

// Marks a calc dropped in slow mode, which skips DrawFps's measurement.
static void M_SetCalcDropped(const bool dropped)
{
    m_Gameplay.calc_dropped = dropped;
    Ascii_SkipMeasure(dropped);
}

// Runs the player in its slot of the update chain.
static CHAIN_STATUS M_CalcPlayer(void *const arg)
{
    const PLAYER_RESULT result = Player_UpdateState();
    if (result.out_of_lives) {
        Session_SetOutOfLives(true);
    }
    Player_UpdateMove();
    return CHAIN_CONTINUE;
}

// Runs the interface in its slot of the update chain, and opens the stage
// end once the dialogue or the stage clear screen ends the stage.
static CHAIN_STATUS M_CalcGui(void *const arg)
{
    if (Gui_Update().stage_ended) {
        Scene_Notify(SCENE_EVENT_STAGE_CLEAR);
    }
    return CHAIN_CONTINUE;
}

// Draws the random numbers of the original's stats checksum keys: 16
// integers, 9 floats, then 5 integers.
static void M_DrawStatsChecksumKeys(void)
{
    for (int32_t i = 0; i < 16; i++) {
        Random_U32InRange(100000);
    }
    for (int32_t i = 0; i < 9; i++) {
        Random_F32();
    }
    for (int32_t i = 0; i < 5; i++) {
        Random_U32InRange(100000);
    }
}

static RESULT M_NewGame(void)
{
    // The original allocates a block of random size, then fills its
    // checksum keys.
    Random_U32InRange(0xffff);
    M_DrawStatsChecksumKeys();
    Session_StartGame((uint8_t)g_Settings->lives, g_Settings->slowdown);
    MUST(Player_Register(M_CalcPlayer), "player");
    if (!g_Session->run.in_replay) {
        Session_SetLives((float)g_Session->run.start_lives);
        Session_DrawChecksumKeys();
        Session_SetBombs((float)X87_Ftol(g_Player->shot_type.bombs));
    }
    Playfield_ResetArea();
    Session_SetPower(0.0f);
    Session_DrawChecksumKeys();
    Session_ResetScore();
    Progress_Save();
    Progress_LoadGameProgress();
    Session_ResetRank();
    Session_ResetStats();
    if (g_Session->run.in_replay || g_Session->run.in_spell_card_practice) {
        Session_SetScoreDisabled(false);
    } else {
        Progress_CountPlay();
    }
    return OK;
}

// Returns the power that a practice starts the stage with: by the stage,
// or in spell card practice by the card.
static float M_GetPracticePower(void)
{
    if (g_Session->run.in_spell_card_practice) {
        const int32_t card = g_Session->run.practice_spell_card;
        return card <= 1 ? 30.0f : card <= 12 ? 80.0f : 128.0f;
    }
    switch (g_Session->run.stage) {
    case STAGE_1:
        return 0.0f;
    case STAGE_2:
        return 112.0f;
    default:
        return 128.0f;
    }
}

// Starts the spell backgrounds from script 2 in a card practice on
// stage 6A, 6B or Extra, as the boss dialogue does in a game, but for the
// listed cards, which keep those of the stage start.
static void M_UsePracticeSpellBackgrounds(void)
{
    if (!g_Session->run.in_spell_card_practice) {
        return;
    }
    const int32_t card = g_Session->run.practice_spell_card;
    bool keeps;
    switch (g_Session->run.stage) {
    case STAGE_6A:
        keeps = card >= 0x77 && card <= 0x7a;
        break;
    case STAGE_6B:
        keeps = card >= 0x93 && card <= 0x96;
        break;
    case STAGE_EXTRA:
        keeps = (card >= 0xbf && card <= 0xc1) || card == 0xd5;
        break;
    default:
        return;
    }
    if (!keeps) {
        Stage_UseSpellBackgrounds(2, g_Stage->spell_background.count);
    }
}

// Plays the song that the stage starts with, or the practised card's.
// After a retry, a card whose song does not start again keeps it.
static void M_PlayMusic(void)
{
    if (!g_Session->run.in_spell_card_practice) {
        Sound_PlayMusic(g_Stage->data.song_paths[0]);
        if (!g_Session->run.in_replay && !g_Session->run.in_demo) {
            Progress_MarkBgmHeard(m_StageBgms[g_Session->run.stage]);
        }
        return;
    }
    const GUI_PRACTICE_SONG *const song = Gui_GetPracticeSong();
    if (song == nullptr || (g_Session->run.retried && !song->restarts)) {
        return;
    }
    Sound_PlayMusic(song->path);
    if (!g_Session->run.in_replay && !g_Session->run.in_demo) {
        Progress_MarkBgmHeard(song->bgm);
    }
}

// Starts the stage: a new game unless the stage before was cleared, the
// replay's stage, then the stage's modules, the recording and the music.
// Last, holds the screen effects for two counts and ends the loading
// fade, as the end of the original's loading thread does. Sets
// *replay_failed when the replay or its stage fails to load.
static RESULT M_StartStage(bool *const replay_failed)
{
    Session_UpdateShotIndex();
    Progress_StartPlayTime();
    GameTime_Resume();
    if (!g_Session->run.stage_cleared) {
        MUST(M_NewGame());
    } else {
        Session_ResetStageStats();
        MUST(Player_Register(M_CalcPlayer), "player");
    }
    Session_StartStage();
    if (g_Session->run.in_practice) {
        Session_SetPower(M_GetPracticePower());
        Session_DrawChecksumKeys();
    }
    *replay_failed = false;
    if (g_Session->run.in_replay) {
        Session_ResetRank();
        *replay_failed = !Result_Log(
            Replay_Register(REPLAY_PLAY, m_Gameplay.replay_path),
            LOG_LEVEL_ERROR);
        // The draws count in generated, but the seed goes back.
        const uint16_t seed = g_Random->seed;
        Session_DrawChecksumKeys();
        Random_RestoreSeed(seed);
    }
    Session_SetRngSeed(g_Random->seed);
    MUST(Stage_Register(), "stage background");
    MUST(BulletPool_Register(), "bullets");
    MUST(EnemyPool_Register(), "enemies");
    MUST(EffectPool_Register(), "effects");
    MUST(Gui_Register(M_CalcGui), "interface");
    MUST(Gui_RegisterDraw(), "interface");
    MUST(SpellCard_Register(), "spell card");
    if (!g_Session->run.in_replay) {
        Result_Ignore(Replay_Register(REPLAY_RECORD, "replay/th8_00.rpy"));
    }
    M_UsePracticeSpellBackgrounds();
    Session_SetOutOfLives(false);
    if (!g_Session->run.stage_cleared) {
        Saves_ResetFrames();
    }
    Session_PrepareStage();
    Ascii_Reset();
    Ascii_StartScripts();
    Ascii_MeasureLoad();
    Ascii_SetRing(0, g_AsciiText->ring_radius);
    M_SetCalcDropped(false);
    Gui_ShowBossName();
    M_PlayMusic();
    ScreenEffect_StopFor(2);
    ScreenEffect_EndLoadingFade();
    return OK;
}

// Ends the stage: stops the music unless a card practice starts again
// with its song, removes the stage's modules, ends the recorded stage,
// stops counting the play time and holds the screen effects for a count.
static void M_EndStage(void)
{
    if (!g_Session->run.in_spell_card_practice || !g_Session->run.retried) {
        Sound_StopMusic();
    }
    SpellCard_Remove();
    Stage_Remove();
    BulletPool_Remove();
    Player_Remove();
    EnemyPool_Remove();
    EffectPool_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
    if (!g_Session->run.in_replay) {
        Replay_EndStage();
    }
    Progress_StopPlayTime();
    Session_SetPlaying(false);
    Ascii_SetRing(0, g_AsciiText->ring_radius);
    Ascii_Reset();
    M_SetCalcDropped(false);
    Session_SetStageFrames(0);
    ScreenEffect_StopFor(1);
}

// Returns whether the demo ended.
static bool M_RunDemo(void)
{
    if (Buttons_IsPressed(BUTTONS_MASK_any)) {
        m_DemoLeft = true;
        Scene_Notify(SCENE_EVENT_DONE);
    }
    m_Gameplay.demo_frames++;
    const int32_t fade = m_Gameplay.demo_fade_frame;
    if (m_Gameplay.demo_frames == fade) {
        ScreenEffect_FadeOut(120, 0);
        Sound_FadeOutMusic(3.0f);
    }
    if (m_Gameplay.demo_frames >= fade + 120) {
        m_DemoLeft = true;
        Scene_Notify(SCENE_EVENT_DONE);
        return true;
    }
    return false;
}

// Drops calcs of a slow replay so that it plays at the frame rate it was
// recorded at.
static bool M_DropsSlowPlayback(void)
{
    if (!g_Session->run.in_replay
        || g_ReplayPlayback->speed != REPLAY_SPEED_SLOW || Gui_IsMsgRunning()) {
        return false;
    }
    m_Gameplay.drop_frames++;
    const int16_t fps = g_ReplayPlayback->fps;
    const uint32_t frames = m_Gameplay.drop_frames;
    return (fps < 20 && frames % 3 != 0)
        || (fps >= 20 && fps < 30 && frames % 2 != 0)
        || (fps >= 30 && fps < 40 && frames % 3 == 0)
        || (fps >= 40 && fps < 50 && frames % 6 == 0);
}

// Drops calcs in slow mode, more of them the more bullets show.
static bool M_DropsSlowMode(void)
{
    M_SetCalcDropped(false);
    m_Gameplay.drop_frames++;
    const int32_t bullets = g_BulletPool->count;
    const uint32_t frames = m_Gameplay.drop_frames;
    if ((bullets >= 320 && frames % 3 == 0)
        || (bullets < 320 && bullets >= 224 && frames % 4 == 0)
        || (bullets < 224 && bullets >= 128 && frames % 5 == 0)) {
        M_SetCalcDropped(true);
        return true;
    }
    if (bullets < 128) {
        m_Gameplay.drop_frames = 0;
    }
    return false;
}

// Opens the pause. The checksum update counts its draws in generated, but
// the seed goes back.
static void M_Pause(void)
{
    Scene_Notify(SCENE_EVENT_PAUSE);
    Playfield_ResetArea();
    Sound_PauseMusic();
    Sound_PlayEffect(SOUND_EFFECT_PAUSE);
    Progress_AddPlayTime();
    const uint16_t seed = g_Random->seed;
    Progress_CountPause();
    Session_DrawChecksumKeys();
    Random_RestoreSeed(seed);
}

static CHAIN_STATUS M_Update(void)
{
    if (!g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE)
        && !g_Session->run.in_demo && !m_Gameplay.calc_dropped
        && Buttons_IsPressed(BUTTONS_MASK_menu)) {
        M_Pause();
    }
    Playfield_Update();
    if (M_DropsSlowPlayback()) {
        return CHAIN_STOP;
    }
    if (g_Session->run.in_demo && M_RunDemo()) {
        return CHAIN_STOP;
    }
    Session_SetPlaying(
        !g_Session->run.out_of_lives && !Scene_IsOpen(SCENE_PAUSE));
    if (Scene_IsOpen(SCENE_PAUSE) || g_Session->run.out_of_lives) {
        return CHAIN_STOP;
    }
    Session_CountScore();
    if (g_Session->run.score_disabled && M_DropsSlowMode()) {
        return CHAIN_STOP;
    }
    Session_SetStageFrames(g_Session->run.stage_frames + 1);
    return CHAIN_CONTINUE;
}

// Writes the session and the demo up for the run that start describes.
static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    Replay_SetSpeed(
        start->kind == SCENE_EVENT_START_REPLAY
            ? (REPLAY_SPEED)start->replay_choice
            : REPLAY_SPEED_NORMAL);
    if (start->kind == SCENE_EVENT_START_GAME) {
        return;
    }
    const size_t size = strlen(start->replay_path) + 1;
    ASSERT(size <= sizeof(m_Gameplay.replay_path));
    memcpy(m_Gameplay.replay_path, start->replay_path, size);
    if (start->kind == SCENE_EVENT_START_DEMO) {
        m_Gameplay.demo_frames = 0;
        m_Gameplay.demo_fade_frame = start->demo_fade_frame;
    }
}

// The original's game manager stops drawing from the calc that leaves a
// demo, so the screen keeps the demo's last frame until the title draws.
static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    return m_DemoLeft ? CHAIN_STOP : CHAIN_CONTINUE;
}

static RESULT M_Begin(const SCENE from)
{
    m_DemoLeft = false;
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    MUST(Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY));
    if (g_SceneStack->payload != nullptr) {
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        M_Start(g_SceneStack->payload);
    }
    const SCENE_EVENT event = g_SceneStack->event;
    if (event != SCENE_EVENT_NEXT_STAGE && event != SCENE_EVENT_RETRY) {
        Session_SetStageCleared(false);
        Session_SetRetried(false);
    }
    Session_SetStageFrames(0);
    if (from == SCENE_TITLE) {
        ScreenEffect_StartLoadingFade();
    }
    bool replay_failed = false;
    const RESULT started = M_StartStage(&replay_failed);
    if (!IS_OK(started)) {
        Chain_Remove(&m_HoldElem);
        M_EndStage();
        return started;
    }
    if (replay_failed) {
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
        return OK;
    }
    Session_SetPlaying(true);
    return OK;
}

// Ends the stage. A retry starts again from stage 1, but in a practice
// and in Extra from the stage being played.
static void M_End(const SCENE to)
{
    Chain_Remove(&m_HoldElem);
    const SCENE_EVENT event = g_SceneStack->event;
    Session_SetStageCleared(event == SCENE_EVENT_NEXT_STAGE);
    Session_SetRetried(event == SCENE_EVENT_RETRY);
    M_EndStage();
    Session_EndScore();
    if (g_Session->run.retried && !g_Session->run.in_practice
        && g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        Session_SetStage(STAGE_1);
    }
    if (to == SCENE_TITLE || event == SCENE_EVENT_RETRY) {
        Replay_Discard();
    }
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    Ascii_SkipMeasure(false);
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
