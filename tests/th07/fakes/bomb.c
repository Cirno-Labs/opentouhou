// Implements th07/bomb.h: counts the updates and draws in fake_Bomb and
// runs no bomb.
#include "th07/bomb.h"

#include "tests/th07/fakes/fake.h"
#include "th07/anm.h"

FAKE_BOMB fake_Bomb;

void Bomb_Update(void)
{
    fake_Bomb.update_count++;
}

void Bomb_Draw(const ANM_DRAW *const draw)
{
    fake_Bomb.draw_count++;
}
