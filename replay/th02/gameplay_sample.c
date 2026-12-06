#include "replay/th02/gameplay_sample.h"

#include "th02/background.h"
#include "th02/player.h"
#include "th02/score.h"
#include "th02/stage.h"

#include "pc98/zun/random.h"

void Th02_SampleGameplay(TH02_GAMEPLAY_SAMPLE *const out)
{
    *out = (TH02_GAMEPLAY_SAMPLE) {
        .score = g_Score->value,
        .lives = g_Score->lives,
        .bombs = g_Score->bombs,
        .power = g_Player->power,
        .rng = g_Random->seed,
        .rng_cursor = g_Random->cursor,
        .player_x = g_Player->current.x,
        .player_y = g_Player->current.y,
    };
}

uint32_t Th02_LoadedTileSources(void)
{
    return g_Background->last_source + 1u;
}
