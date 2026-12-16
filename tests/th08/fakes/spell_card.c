// Implements th08/spell_card.h: records the calls in fake_SpellCard and
// keeps the flags of fake_SpellCard.state as the module does, without a
// bonus, a ring or banners.
#include "th08/spell_card.h"

#include "tests/th08/fakes/fake.h"
#include "th08/gui.h"

FAKE_SPELL_CARD fake_SpellCard;
const SPELL_CARD *const g_SpellCard = &fake_SpellCard.state;

RESULT SpellCard_Register(void)
{
    return OK;
}

void SpellCard_Remove(void)
{
}

void SpellCard_Start(
    const int32_t card, const char *const name, const int32_t face,
    const uint32_t bonus, ENEMY *const enemy, const char *const comment,
    const char *const note, const char *const note2)
{
    SPELL_CARD *const sc = &fake_SpellCard.state;
    fake_SpellCard.start_count++;
    sc->active = true;
    sc->capture = true;
    sc->timed_out = false;
    sc->captured = false;
    sc->bombed = false;
    sc->name_only = false;
    sc->card = card;
    sc->name = name;
    sc->enemy = enemy;
    sc->bonus = bonus;
    sc->start_bonus = bonus;
}

void SpellCard_StartNameOnly(const char *const name)
{
    fake_SpellCard.name_only_count++;
    fake_SpellCard.state.name_only = true;
    fake_SpellCard.state.active = false;
    fake_SpellCard.state.name = name;
}

void SpellCard_End(void)
{
    SPELL_CARD *const sc = &fake_SpellCard.state;
    fake_SpellCard.end_count++;
    if (sc->active && !sc->timed_out && sc->capture) {
        sc->captured = true;
    }
    sc->active = false;
    sc->enemy = nullptr;
}

void SpellCard_Abort(void)
{
    fake_SpellCard.abort_count++;
    fake_SpellCard.state.active = false;
}

void SpellCard_EndName(void)
{
    fake_SpellCard.end_name_count++;
}

void SpellCard_ShowBombName(
    const int32_t face, const char *const name, const int32_t sprite)
{
    fake_SpellCard.bomb_name_count++;
    fake_SpellCard.bomb_name_face = face;
    fake_SpellCard.bomb_name = name;
    fake_SpellCard.bomb_name_sprite = sprite;
}

void SpellCard_EndBombName(void)
{
    fake_SpellCard.end_bomb_name_count++;
}

void SpellCard_AddBonus(const int32_t amount)
{
    fake_SpellCard.bonus_added += amount;
}

void SpellCard_TimeOut(void)
{
    fake_SpellCard.time_out_count++;
    fake_SpellCard.state.capture = false;
    fake_SpellCard.state.timed_out = true;
    fake_SpellCard.state.bonus = 0;
}

void SpellCard_LoseCapture(void)
{
    fake_SpellCard.lose_capture_count++;
    fake_SpellCard.state.capture = false;
    fake_SpellCard.state.bonus = 0;
}

void SpellCard_LoseCaptureToBomb(void)
{
    fake_SpellCard.lose_to_bomb_count++;
    fake_SpellCard.state.capture = false;
    fake_SpellCard.state.bonus = 0;
    fake_SpellCard.state.bombed = fake_SpellCard.state.active;
}

void SpellCard_KeepBonus(void)
{
    fake_SpellCard.keep_bonus_count++;
    fake_SpellCard.state.start_bonus = SPELL_CARD_KEPT_BONUS;
}

void SpellCard_FreezeBonus(const bool frozen)
{
    fake_SpellCard.state.bonus_frozen = frozen;
}

void SpellCard_FixEffect(const bool fixed)
{
    fake_SpellCard.state.effect_fixed = fixed;
}

void SpellCard_SetEffectPos(const VEC3 pos)
{
    fake_SpellCard.effect_pos = pos;
}

void SpellCard_SwapBossFaces(void)
{
    fake_SpellCard.state.boss_faces_swapped =
        !fake_SpellCard.state.boss_faces_swapped;
}

int32_t SpellCard_FaceSprite(const int32_t face)
{
    const bool swapped = face >= 2 && fake_SpellCard.state.boss_faces_swapped;
    return GUI_FACE_FIRST_SPRITE(swapped ? face ^ 1 : face);
}
