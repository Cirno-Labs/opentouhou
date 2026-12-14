#include "th09/player/shots.h"

#include "th09/player/character.h"

#include "core/base/assert.h"

#define M_GATHER(out, from, field, count)                                      \
    for (int32_t i = 0; i < (count); i++) {                                    \
        if ((from)->field[i] != nullptr) {                                     \
            ASSERT((out)->field[i] == nullptr);                                \
            (out)->field[i] = (from)->field[i];                                \
        }                                                                      \
    }

void Player_GatherShotCallbacks(SHOT_CALLBACKS *const out)
{
    *out = (SHOT_CALLBACKS) {};
    for (int32_t c = 0; c < 16; c++) {
        const SHOT_CALLBACKS *const shots = &g_PlayerCharacters[c]->shots;
        M_GATHER(out, shots, fire, SHOT_FIRE_COUNT);
        M_GATHER(out, shots, update, SHOT_UPDATE_COUNT);
        M_GATHER(out, shots, draw, SHOT_DRAW_COUNT);
        M_GATHER(out, shots, hit, SHOT_HIT_COUNT);
    }
}
