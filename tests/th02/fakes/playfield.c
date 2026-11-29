#include "tests/th02/fakes/playfield.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

PLAYFIELD_PAGES fake_Playfield;
const PLAYFIELD_PAGES *const g_PlayfieldPages = &fake_Playfield;

void Playfield_Clear(void)
{
    Fake_Called("Playfield_Clear");
    memset(&fake_Playfield, 0, sizeof(fake_Playfield));
}

void Playfield_ResetPages(void)
{
    Fake_Called("Playfield_ResetPages");
    fake_Playfield.front = 1;
    fake_Playfield.back = 0;
}

void Playfield_SetScroll(const int16_t scroll)
{
    Fake_Called("Playfield_SetScroll");
    fake_Playfield.scroll = scroll;
}

void Playfield_Flip(void)
{
    Fake_Called("Playfield_Flip");
    const uint8_t front = fake_Playfield.front;
    fake_Playfield.front = fake_Playfield.back;
    fake_Playfield.back = front;
}
