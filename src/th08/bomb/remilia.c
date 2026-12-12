#include "th08/bomb.h"
#include "th08/player.h"
#include "th08/sound.h"

#include "stg/random.h"
#include "stg/timer.h"

#define M_BAT_COUNT 4 // the options that gather on the player
#define M_GATHER_FRAMES 60
#define M_RING_INTERVAL 10
#define M_NO_ITEM 6
#define M_BAT_INTERRUPT 2

// Holds how a bomb runs: the player's speed once the bats gather, the
// final width of its rings, and the frame its bats return to their places.
typedef struct {
    float speed_scale;
    float ring_width;
    int32_t back;
} M_BATS;

static const M_BATS m_BombBats = {
    .speed_scale = 2.0f,
    .ring_width = 64.0f,
    .back = 239,
};

static const M_BATS m_LastWordBats = {
    .speed_scale = 3.0f,
    .ring_width = 128.0f,
    .back = 279,
};

// Holds where each bat sits around the player.
static const VEC3 m_BatOffsets[M_BAT_COUNT] = {
    { -32.0f, 0.0f, 0.0f },
    { 0.0f, -32.0f, 0.0f },
    { 0.0f, 32.0f, 0.0f },
    { 32.0f, 0.0f, 0.0f },
};

// Keeps where each bat circled as the bomb starts, and holds the player
// still.
static void M_Start(BOMB *const bomb)
{
    Sound_PlayEffect(SOUND_EFFECT_GUN);
    for (int32_t i = 0; i < M_BAT_COUNT; i++) {
        bomb->parts[i].pos = Player_GetBombOption(i)->center;
    }
    Sound_PlayEffect(SOUND_EFFECT_POWER_1);
    bomb->spawn_count = 0;
    bomb->speed_scale = 0.0f;
}

// Eases the bats in to their places around the player over 60 frames.
static void M_Gather(BOMB *const bomb)
{
    float t = Timer_GetFloat(&bomb->timer) / (float)M_GATHER_FRAMES;
    t *= t;
    for (int32_t i = 0; i < M_BAT_COUNT; i++) {
        const VEC3 from = bomb->parts[i].pos;
        const VEC3 to = Vec3_Add(bomb->player_pos, m_BatOffsets[i]);
        Player_GetBombOption(i)->center =
            Vec3_Add(Vec3_Scale(Vec3_Sub(to, from), t), from);
    }
}

// Holds the bats in their places around the player.
static void M_Hold(const BOMB *const bomb)
{
    for (int32_t i = 0; i < M_BAT_COUNT; i++) {
        Player_GetBombOption(i)->center =
            Vec3_Add(bomb->player_pos, m_BatOffsets[i]);
    }
}

// Clears a circle of 96 around the player, sends a wavy ring out every 10
// frames and, while she fires, clears a cross 96 wide through her.
static void M_Clear(BOMB *const bomb, const M_BATS *const bats)
{
    if (Bomb_HasTickedEvery(bomb, M_RING_INTERVAL)) {
        const VEC3 to = { 192.0f, Random_F32InRange(128.0f), 0.0f };
        Bomb_StartFadingRing(bomb, 0, 4.0f, to, 64.0f, bats->ring_width);
    }
    if (g_Player->shots.fire_timer.current >= 5) {
        Player_AddHitArea(bomb->player_pos, 96.0f, 800.0f, M_NO_ITEM, 0);
        Player_AddHitArea(bomb->player_pos, 800.0f, 96.0f, M_NO_ITEM, 0);
    }
}

// Gathers the bats, then speeds the player up and lets the shot type fire
// its bomb table until the bats return.
static void M_Update(BOMB *const bomb, const M_BATS *const bats)
{
    if (bomb->timer.current < M_GATHER_FRAMES) {
        M_Gather(bomb);
        return;
    }
    if (Bomb_HasTickedTo(bomb, M_GATHER_FRAMES)) {
        bomb->speed_scale = bats->speed_scale;
        for (int32_t i = 0; i < M_BAT_COUNT; i++) {
            Player_GetBombOption(i)->vm.pending_interrupt = M_BAT_INTERRUPT;
        }
    }
    M_Hold(bomb);
    Player_AddHitAreaCircle(bomb->player_pos, 96.0f, 0.0f, 0, M_NO_ITEM);
    M_Clear(bomb, bats);
    if (Bomb_HasTickedTo(bomb, bats->back)) {
        for (int32_t i = 0; i < M_BAT_COUNT; i++) {
            PLAYER_OPTION *const bat = Player_GetBombOption(i);
            bat->state = PLAYER_OPTION_STARTING;
            Timer_Set(&bat->timer, 0);
        }
    }
}

static void M_UpdateBomb(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 240, 290);
        M_Start(bomb);
    }
    M_Update(bomb, &m_BombBats);
}

static void M_DrawBomb(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80d02020u);
}

static void M_UpdateLastWord(BOMB *const bomb)
{
    if (Bomb_IsStarting(bomb)) {
        Bomb_SetUp(bomb, 280, 320);
        M_Start(bomb);
    }
    M_Update(bomb, &m_LastWordBats);
}

static void M_DrawLastWord(BOMB *const bomb, const ANM_DRAW *const draw)
{
    Bomb_Tint(bomb, 0x80f00000u);
}

const BOMB_STRATEGY g_BombRemilia = {
    .bomb = {
        .update = M_UpdateBomb,
        .draw = M_DrawBomb,
        .name = STRING_BOMB_REMILIA,
    },
    .last_word = {
        .update = M_UpdateLastWord,
        .draw = M_DrawLastWord,
        .name = STRING_BOMB_REMILIA_LAST_WORD,
        .banner_sprite = 1,
    },
    .face = 1,
};
