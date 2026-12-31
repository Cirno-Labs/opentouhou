// Fakes th11/spell_card.h, logging its calls.
#include "th11/spell_card.h"

#include "tests/th11/fakes/fake.h"

// Shows a card that never starts.
static SPELL_CARD m_Card;

const SPELL_CARD *const g_SpellCard = &m_Card;

RESULT SpellCard_Register(const VEC3 *const player_pos)
{
    Fake_Log("spell");
    return OK;
}

void SpellCard_Remove(void)
{
    Fake_Log("~spell");
}

void SpellCard_SetEnabled(const bool enabled)
{
}

void SpellCard_LoseCapture(void)
{
}
