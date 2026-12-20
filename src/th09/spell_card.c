#include "th09/spell_card.h"

#include "th09/anm.h"
#include "th09/enemy/pool.h"
#include "th09/engine_config.h"
#include "th09/game_time.h"
#include "th09/gui.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/stage.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 0x11
#define M_DRAW_PRIORITY 0x18
#define M_HOLD_FRAMES 30
#define M_ATTACK_FRAMES 0xc0
#define M_ITEM_GAUGE_COST 500
// front.anm's, by side for the banner.
#define M_BANNER_SCRIPT (GUI_FRONT_SPRITE + 0x12)
#define M_FIRST_LEVEL_SCRIPT (GUI_FRONT_SPRITE + 0x1e)
#define M_DIGIT_SPRITE (GUI_FRONT_SPRITE + 0x19)
#define M_KIND_SPRITE (GUI_FRONT_SPRITE + 0x15)
// text.anm's, numbered from 0x700, by side.
#define M_NAME_SPRITE 0x704
#define M_NAME_COLOR 0xfffffe
#define M_NAME_DROP 10.0f // below the banner

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_ELEMS;

static SPELL_CARD m_Cards[SIDE_SHARED];
static M_ELEMS m_Elems[SIDE_SHARED];

const SPELL_CARD *const g_SpellCards = m_Cards;

// By SPELL_CARD_LEVEL: the life and the score of the enemy that starts it.
static const struct {
    int32_t life;
    int32_t score;
} m_Enemies[SPELL_CARD_LEVEL_COUNT] = {
    { 30, 1000 },
    { 30, 10000 },
    { 1400, 1000 },
};

static SIDE_ID M_Other(const SIDE_ID side)
{
    return side == SIDE_P1 ? SIDE_P2 : SIDE_P1;
}

static SIDE_ID M_Side(const SPELL_CARD *const card)
{
    return (SIDE_ID)(card - m_Cards);
}

// Starts the banner with the name of the last attack started.
static void M_ShowBanner(SPELL_CARD *const card)
{
    const SIDE_ID side = M_Side(card);
    Anm_StartScript(&card->banner, M_BANNER_SCRIPT + side);
    Anm_SetSprite(&card->banner_name, M_NAME_SPRITE + side);
    card->banner_name.scale_x = 1.0f;
    card->banner_name.scale_y = 1.0f;
    if (card->config_name != nullptr) {
        Result_Log(
            Anm_RenderTextCentered(
                &card->banner_name, M_NAME_COLOR, 0, "%s", card->config_name),
            LOG_LEVEL_WARNING);
        return;
    }
    char *name = nullptr;
    const size_t size = strlen(card->name);
    RESULT result = Cp932_DecodeText(card->name, size, &name);
    if (IS_OK(result)) {
        result = Anm_RenderTextCentered(
            &card->banner_name, M_NAME_COLOR, 0, "%s", name);
    }
    Result_Log(result, LOG_LEVEL_WARNING);
    Mem_Free(name);
}

// Spawns the enemy of the attack in slot, which the character ECL places.
static void M_StartSlot(
    SPELL_CARD *const card, SPELL_CARD_SLOT *const slot,
    const SPELL_CARD_LEVEL level)
{
    const SIDE_ID side = M_Side(card);
    const SIDE_ID other = M_Other(side);
    const char *const name = g_Players[other].shot_type->spell_names[level];
    snprintf(
        card->name, sizeof(card->name), "%.*s", SHOT_TYPE_SPELL_NAME_SIZE,
        name);
    card->config_name = EngineConfig_GetSpellName(
        g_Session->run.characters[other], (int32_t)level, nullptr);
    slot->level = level;
    slot->name = SPELL_CARD_NAME_WAITING;
    slot->active = true;
    // The original passes a position that it never sets.
    const VEC3 pos = { 0.0f, 0.0f, 0.0f };
    EnemyPool_Spawn(
        side, ECL_FILE_CHARACTER, level, pos, m_Enemies[level].life, -2,
        m_Enemies[level].score, false);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    SPELL_CARD *const card = arg;
    const SIDE_ID side = M_Side(card);
    if (card->attack.name >= SPELL_CARD_NAME_DUE) {
        if (!card->boss.active && card->attack.active) {
            M_ShowBanner(card);
        }
        card->attack.name = SPELL_CARD_NAME_NONE;
    }
    if (card->boss.name >= SPELL_CARD_NAME_DUE) {
        if (card->boss.active) {
            M_ShowBanner(card);
        }
        card->boss.name = SPELL_CARD_NAME_NONE;
    }
    if (Session_IsHeld() && card->frames.current > M_HOLD_FRAMES) {
        Session_SetHeld(side, false);
    }
    if (card->attack.active && card->frames.current > M_ATTACK_FRAMES) {
        if (!card->boss.active) {
            card->banner.visible = false;
        }
        card->attack.active = false;
    }
    if (card->boss.active && EnemyPool_FindAttack(side, 3) == nullptr) {
        card->banner.visible = false;
        card->boss.active = false;
        Sound_PlayEffect(SOUND_EFFECT_SHOT_0_ALT);
        Stage_Reset(side);
    }
    if (Anm_Step(&card->banner)) {
        card->banner.visible = false;
    }
    for (int32_t i = 0; i < SPELL_CARD_LEVEL_SPRITE_COUNT; i++) {
        if (Anm_Step(&card->levels[i])) {
            card->levels[i].visible = false;
        }
    }
    Timer_TickAt(&card->frames, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static void M_DrawPlaced(
    ANM_VM *const vm, const SIDE_ID side, const ANM_DRAW *const draw)
{
    vm->pos = Playfield_ToScreen(side, vm->pos_offset);
    vm->pos.z = 0.0f;
    Anm_DrawUnrotated(vm, draw);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    SPELL_CARD *const card = arg;
    const SIDE_ID side = M_Side(card);
    const ANM_DRAW draw = Playfield_GetDraw(side);
    ANM_VM *const banner = &card->banner;
    if (banner->visible) {
        M_DrawPlaced(banner, side, &draw);
        // The name takes the banner's look, as the original copies its
        // flags.
        ANM_VM *const name = &card->banner_name;
        name->pos = banner->pos;
        name->pos.y += M_NAME_DROP;
        name->color = banner->color;
        name->shown = banner->shown;
        name->visible = banner->visible;
        name->blend_mode = banner->blend_mode;
        name->use_pos_offset = banner->use_pos_offset;
        name->use_color2 = banner->use_color2;
        name->flip = banner->flip;
        name->anchor = banner->anchor;
        Anm_DrawUnrotated(name, &draw);
    }
    for (int32_t i = 0; i < SPELL_CARD_LEVEL_SPRITE_COUNT; i++) {
        if (card->levels[i].visible) {
            M_DrawPlaced(&card->levels[i], side, &draw);
        }
    }
    return CHAIN_CONTINUE;
}

RESULT SpellCard_Register(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    SPELL_CARD *const card = &m_Cards[side];
    M_ELEMS *const elems = &m_Elems[side];
    memset(card, 0, sizeof(*card));
    Chain_InitElem(&elems->calc, M_Update, card);
    MUST(Chain_AddCalc(&elems->calc, (int16_t)(M_CALC_PRIORITY + side)));
    Chain_InitElem(&elems->draw, M_Draw, card);
    return Chain_AddDraw(&elems->draw, (int16_t)(M_DRAW_PRIORITY + side));
}

void SpellCard_Remove(const SIDE_ID side)
{
    Chain_Remove(&m_Elems[side].calc);
    Chain_Remove(&m_Elems[side].draw);
}

void SpellCard_Start(const SIDE_ID side, const SPELL_CARD_LEVEL level)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    ASSERT(level >= SPELL_CARD_LEVEL_2 && level < SPELL_CARD_LEVEL_COUNT);
    SPELL_CARD *const card = &m_Cards[side];
    const SIDE_ID other = M_Other(side);
    const PLAYER *const sender = &g_Players[other];
    const bool boss = level == SPELL_CARD_BOSS;
    const int32_t shown = boss ? sender->state.base_level : sender->state.level;
    Session_LowerItemGauge(M_ITEM_GAUGE_COST);
    if (boss) {
        if (EnemyPool_FindAttack(side, 3) != nullptr) {
            return;
        }
        ENEMY *const returned = EnemyPool_FindAttack(other, 3);
        if (returned != nullptr) {
            returned->flags.cancelled = true;
            m_Cards[other].sent.counters++;
        }
        m_Cards[other].sent.bosses++;
        M_StartSlot(card, &card->boss, level);
        Player_RaiseBaseLevel(other);
        Player_RaiseBaseLevel(side);
        Sound_PlayEffect(SOUND_EFFECT_CARD_LOUD);
    } else {
        m_Cards[other].sent.attacks++;
        M_StartSlot(card, &card->attack, level);
        Player_RaiseShotLevel(other);
        Sound_PlayEffect(SOUND_EFFECT_CARD);
    }
    for (int32_t i = 0; i < SPELL_CARD_LEVEL_SPRITE_COUNT; i++) {
        Anm_StartScript(&card->levels[i], M_FIRST_LEVEL_SCRIPT + i);
    }
    Anm_SetSprite(&card->levels[3], M_DIGIT_SPRITE + shown / 10);
    Anm_SetSprite(&card->levels[4], M_DIGIT_SPRITE + shown % 10);
    Anm_SetSprite(&card->levels[2], M_KIND_SPRITE + level);
    Session_SetHeld(side, true);
    Timer_Set(&card->frames, 0);
    Stage_Flash(side, STAGE_FLASH_RED, 30);
    Stage_Flash(other, STAGE_FLASH_BLUE, 30);
    const int32_t character = g_Session->run.characters[other];
    const int32_t faces = PLAYER_FIRST_SPRITE(other)
        + g_PlayerCharacters[character]->hud_script + (side == SIDE_P2 ? 0 : 2);
    Gui_ShowAttackFaces(other, faces);
}

bool SpellCard_ShowName(const SIDE_ID side, const bool boss)
{
    SPELL_CARD *const card = &m_Cards[side];
    SPELL_CARD_SLOT *const slot = boss ? &card->boss : &card->attack;
    if (slot->name == SPELL_CARD_NAME_NONE) {
        return false;
    }
    slot->name = SPELL_CARD_NAME_DUE;
    return true;
}

void SpellCard_Hold(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    Session_SetHeld(M_Other(side), false);
    Session_SetHeld(side, true);
    Timer_Set(&m_Cards[side].frames, 0);
}
