#include "th09/scenes/gameplay.h"

#include "th09/ascii.h"
#include "th09/bullet_pool.h"
#include "th09/buttons.h"
#include "th09/effect_pool.h"
#include "th09/enemy.h"
#include "th09/ex_attack.h"
#include "th09/gui.h"
#include "th09/menu.h"
#include "th09/network.h"
#include "th09/player.h"
#include "th09/replay.h"
#include "th09/scene.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/spell_card.h"
#include "th09/stage.h"

#include "core/base/assert.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 2
#define M_HOLD_PRIORITY 5
#define M_DEMO_FADE_FRAME 6000
#define M_DEMO_FADE_FRAMES 120

static const PLAYER_STRATEGY *const m_Strategies[2] = {
    &g_PlayerHuman,
    &g_PlayerCpu,
};

static const int32_t m_PlayerLevels[DIFFICULTY_COUNT] = { 1, 1, 4, 8, 10 };

static GAMEPLAY m_Gameplay;
static bool m_MatchOver;
// Tells that the match has yet to run its first update since it began.
static bool m_Loaded;
static CHAIN_ELEM m_HoldElem;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

static RESULT M_PickOpponent(void)
{
    if (!g_Session->run.in_replay) {
        Session_SetRngSeed(g_Random->seed);
        Session_PickOpponent();
        return Replay_Register(REPLAY_RECORD, nullptr);
    }
    MUST(Replay_Register(REPLAY_PLAY, m_Gameplay.replay_path));
    Session_PickOpponent();
    return OK;
}

static RESULT M_StartStage(const bool loads)
{
    Session_StartStage(loads);
    m_Gameplay.demo_frames = 0;
    const bool networked = Network_IsRunning();
    Session_SetCharges(networked ? Network_GetCharges() : g_Settings->charges);
    if (loads) {
        Session_StartGame(g_Settings->lives);
        Replay_Discard();
        return M_PickOpponent();
    }
    if (Session_GiveExtend()) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
    }
    MUST(M_PickOpponent());
    if (g_Session->run.mode != SESSION_MODE_MATCH) {
        Session_ResetOpponentStats();
    }
    return OK;
}

static void M_Start(const SCENE_EVENT_START_ARGS *const start)
{
    Session_SetReplay(start->kind != SCENE_EVENT_START_GAME);
    Session_SetDemo(start->kind == SCENE_EVENT_START_DEMO);
    if (start->kind == SCENE_EVENT_START_GAME) {
        return;
    }
    const size_t size = strlen(start->replay_path) + 1;
    ASSERT(size <= sizeof(m_Gameplay.replay_path));
    memcpy(m_Gameplay.replay_path, start->replay_path, size);
}

static bool M_RunDemo(void)
{
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_any)) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
    m_Gameplay.demo_frames++;
    if (m_Gameplay.demo_frames == M_DEMO_FADE_FRAME) {
        ScreenEffect_FadeOutScreen(M_DEMO_FADE_FRAMES, 0);
        Sound_FadeOutMusic(3.0f);
    }
    if (m_Gameplay.demo_frames == M_DEMO_FADE_FRAME + M_DEMO_FADE_FRAMES) {
        Scene_Notify(SCENE_EVENT_DONE);
        return true;
    }
    return false;
}

static CHAIN_STATUS M_HoldDraw(void *const arg)
{
    return Scene_IsSwitching() ? CHAIN_STOP : CHAIN_CONTINUE;
}

static void M_RemoveModules(void)
{
    Chain_Remove(&m_HoldElem);
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Stage_Remove(side);
        Player_Remove(side);
        BulletPool_Remove(side);
        EffectPool_Remove(side);
        EnemyPool_Remove(side);
        SpellCard_Remove(side);
        Gui_RemoveSide(side);
        Gui_RemoveSideDraw(side);
    }
    EffectPool_Remove(SIDE_SHARED);
    ExAttack_Remove();
    Gui_Remove();
    Gui_RemoveDraw();
}

static CHAIN_STATUS M_CalcGui(void *const arg)
{
    switch (Gui_Update()) {
    case GUI_NEXT_STAGE:
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
        break;
    case GUI_NEXT_ENDING:
        Scene_Notify(SCENE_EVENT_GAME_CLEAR);
        break;
    case GUI_NEXT_CONTINUE:
        Session_SetOutOfLives(true);
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
        break;
    case GUI_NEXT_REPLAY_END:
        Scene_Notify(SCENE_EVENT_DONE);
        break;
    case GUI_NEXT_MATCH_OVER:
        if (!m_MatchOver) {
            m_MatchOver = true;
            if (!g_Session->run.in_replay) {
                Scene_Notify(SCENE_EVENT_MATCH_OVER);
            }
        }
        break;
    default:
        break;
    }
    return CHAIN_CONTINUE;
}

static void M_BeginCalc(void)
{
    if (m_MatchOver && g_Session->run.in_replay) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static CHAIN_STATUS M_Update(void)
{
    // The original asks for the title's piece as the load ends, and the
    // match's first message asks for its own in the same calc.
    if (m_Loaded) {
        m_Loaded = false;
        Menu_PlayMusic(0);
    }
    if (m_MatchOver && g_Session->run.in_replay) {
        return CHAIN_STOP;
    }
    if (!g_Session->run.in_demo && !g_Session->run.out_of_lives
        && !g_Session->run.paused
        && Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_menu)) {
        Scene_Notify(SCENE_EVENT_PAUSE);
    }
    if (g_Session->run.paused) {
        return CHAIN_STOP;
    }
    if (g_Session->run.in_demo && M_RunDemo()) {
        return CHAIN_STOP;
    }
    if (g_Session->run.out_of_lives) {
        Session_SetOutOfLives(Scene_IsOpen(SCENE_GAME_OVER));
        return CHAIN_STOP;
    }
    const SESSION_RANK_RESULT rank = Session_AdvanceRank(Gui_IsMsgRunning());
    if (rank.raise_players) {
        Player_RaiseLevel(SIDE_P1);
        Player_RaiseLevel(SIDE_P2);
    }
    if (rank.item >= 0) {
        EnemyPool_SpawnItemCarriers(rank.item);
        Gui_ShowAlarm(SIDE_P1, GUI_ALARM_ITEM);
        Gui_ShowAlarm(SIDE_P2, GUI_ALARM_ITEM);
        Sound_PlayEffect(SOUND_EFFECT_WARNING);
    }
    Session_CountScore();
    if (Session_GiveExtend()) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
    }
    Session_AddFrame();
    return CHAIN_CONTINUE;
}

static RESULT M_Begin(const SCENE from)
{
    m_MatchOver = false;
    m_Loaded = true;
    if (g_SceneStack->payload != nullptr) {
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        M_Start(g_SceneStack->payload);
    }
    const SCENE_EVENT event = g_SceneStack->event;
    const bool loads =
        event != SCENE_EVENT_NEXT_STAGE && event != SCENE_EVENT_RETRY;
    if (from == SCENE_TITLE) {
        ScreenEffect_StartLoadingFade(false);
    }
    Chain_InitElem(&m_HoldElem, M_HoldDraw, nullptr);
    RESULT result = Chain_AddDraw(&m_HoldElem, M_HOLD_PRIORITY);
    if (IS_OK(result)) {
        result = M_StartStage(loads);
    }
    if (IS_OK(result)) {
        result = Gui_Register(M_CalcGui);
    }
    if (IS_OK(result)) {
        result = Gui_RegisterDraw();
    }
    for (SIDE_ID side = SIDE_P1; IS_OK(result) && side < SIDE_SHARED; side++) {
        const PLAYER_STRATEGY *const strategy =
            m_Strategies[g_Session->run.cpu[side] ? 1 : 0];
        result = Stage_Register(side);
        if (IS_OK(result)) {
            result = Player_Register(side, strategy);
        }
        if (IS_OK(result)) {
            result = BulletPool_Register(side);
        }
        if (IS_OK(result)) {
            result = EffectPool_Register(side);
        }
        if (IS_OK(result)) {
            result = EnemyPool_Register(side);
        }
        if (IS_OK(result)) {
            result = SpellCard_Register(side);
        }
        if (IS_OK(result)) {
            result = Gui_RegisterSide(side);
        }
        if (IS_OK(result)) {
            result = Gui_RegisterSideDraw(side);
        }
    }
    if (IS_OK(result)) {
        result = EffectPool_Register(SIDE_SHARED);
    }
    if (IS_OK(result)) {
        result = ExAttack_Register();
    }
    if (!IS_OK(result)) {
        M_RemoveModules();
        Replay_Discard();
        return result;
    }
    Session_ResetRank();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Player_SetLevel(side, m_PlayerLevels[g_Session->run.difficulty]);
    }
    ScreenEffect_EndLoadingFade();
    ScreenEffect_StopFor(2);
    const bool humans = g_Session->run.mode == SESSION_MODE_MATCH
        && !g_Session->run.cpu[SIDE_P1] && !g_Session->run.cpu[SIDE_P2];
    Buttons_SetJoined(!humans);
    Session_SetPlaying(true);
    return OK;
}

static void M_End(const SCENE to)
{
    Session_EndScore();
    Session_EndMatch();
    Session_SetPlaying(false);
    Session_SetPaused(false);
    Buttons_SetJoined(false);
    Session_SetOutOfLives(false);
    Ascii_ClearPopups();
    M_RemoveModules();
    if (to != SCENE_GAMEPLAY) {
        if (g_Session->run.in_replay
            || (to != SCENE_ENDING
                && g_SceneStack->event != SCENE_EVENT_SCORE_ENTRY)) {
            Replay_Discard();
        }
        Network_Close();
    }
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
    m_MatchOver = false;
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .begin_calc = M_BeginCalc,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
