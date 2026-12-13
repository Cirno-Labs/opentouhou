#include "th09/scenes/gameplay.h"

#include "th09/buttons.h"
#include "th09/player.h"
#include "th09/scene.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"
#include "th09/stage.h"

#include "core/base/assert.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 2
// The demo fades out on this calc and ends 120 calcs later.
#define M_DEMO_FADE_FRAME 6000
#define M_DEMO_FADE_FRAMES 120

// By whether the CPU plays the side. player/cpu: the CPU's strategy
// takes slot 1.
static const PLAYER_STRATEGY *const m_Strategies[2] = {
    &g_PlayerHuman,
    &g_PlayerHuman,
};

// The players' shot levels that each match starts with, by difficulty.
static const int32_t m_PlayerLevels[DIFFICULTY_COUNT] = { 1, 1, 4, 8, 10 };

static GAMEPLAY m_Gameplay;

const GAMEPLAY *const g_Gameplay = &m_Gameplay;

// Picks the opponent with the seed that the match records. A replay
// restores its seed first.
static void M_PickOpponent(void)
{
    if (!g_Session->run.in_replay) {
        Session_SetRngSeed(g_Random->seed);
        Session_PickOpponent();
        // replay: start recording, or, from the next stage, record the
        // next stage.
        return;
    }
    // replay: open replay_path, or move on to its next stage, and restore
    // its seed and its settings.
    Session_PickOpponent();
}

// Starts the stage's counters: a new game's when it loads its resources,
// else the next stage's, with the extend that P1's score has reached.
static void M_StartStage(const bool loads)
{
    Session_StartStage(loads);
    m_Gameplay.demo_frames = 0;
    // saves: the high score entry takes today's date.
    // replay: the match plays with a copy of the settings.
    if (loads) {
        Session_StartGame(g_Settings->lives);
        M_PickOpponent();
        return;
    }
    if (Session_GiveExtend()) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
    }
    M_PickOpponent();
    if (g_Session->run.mode != SESSION_MODE_MATCH) {
        Session_ResetOpponentStats();
    }
}

// Writes the session up for the match that start describes.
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

// Returns whether the demo ended.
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

// Removes the match's modules, in the order that they were added.
static void M_RemoveModules(void)
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Stage_Remove(side);
        Player_Remove(side);
    }
}

static CHAIN_STATUS M_Update(void)
{
    // buttons: outside a match of two humans, both sides read the system
    // input.
    // sound: the first calc after loading plays the match's music.
    // pause: the pause button opens the pause outside a demo while no
    // menu is open, and every menu holds the match.
    if (g_Session->run.in_demo && M_RunDemo()) {
        return CHAIN_STOP;
    }
    // gui: the rank holds while the dialogue runs.
    const SESSION_RANK_RESULT rank = Session_AdvanceRank(false);
    if (rank.raise_players) {
        Player_RaiseLevel(SIDE_P1);
        Player_RaiseLevel(SIDE_P2);
    }
    if (rank.item >= 0) {
        // enemy: spawn a pair of item enemies holding rank.item, one per
        // side. gui: flash both sides' item markers.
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
    // game: the loading sprites show over the screen.
    M_StartStage(loads);
    // gui: load the interface. Then per side, in side order: stage,
    // player, bullets, effects (0x100, 7), enemies, spell card, the side's
    // interface. Then the shared effects (0x320, 1) and the extra attacks.
    // A module that fails to load removes the match's modules again and
    // fails the begin. The original loads both players' sprites before
    // the sides; the player loads its side's as it registers.
    RESULT result = OK;
    for (SIDE_ID side = SIDE_P1; IS_OK(result) && side < SIDE_SHARED; side++) {
        // player/cpu: a CPU side moves slowly with focus, whatever its
        // charge setting.
        const PLAYER_STRATEGY *const strategy =
            m_Strategies[g_Session->run.cpu[side] ? 1 : 0];
        result = Stage_Register(side);
        if (IS_OK(result)) {
            result = Player_Register(side, strategy);
        }
    }
    if (!IS_OK(result)) {
        M_RemoveModules();
        return result;
    }
    Session_ResetRank();
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        Player_SetLevel(side, m_PlayerLevels[g_Session->run.difficulty]);
    }
    ScreenEffect_EndLoadingFade();
    Session_SetPlaying(true);
    return OK;
}

// Ends the match: shows the whole score and records what it played.
static void M_End(const SCENE to)
{
    Session_EndScore();
    Session_EndMatch();
    Session_SetPlaying(false);
    // saves: fill the high score entry from P1's score and character.
    // replay: a match that frees its resources ends its replay.
    // Remove the modules that the begin loaded, then play the sounds
    // still queued.
    M_RemoveModules();
}

void Gameplay_Reset(void)
{
    memset(&m_Gameplay, 0, sizeof(m_Gameplay));
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};
