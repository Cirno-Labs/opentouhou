#include "shell/scene.h"

#include <stdlib.h>

// Scene_Init stops at a row with two moves.

enum SCENE : int32_t {
    SCENE_ONLY = 1,
    SCENE_COUNT,
};

enum SCENE_EVENT : int32_t {
    SCENE_EVENT_GO,
};

static const SCENE_EDGE m_Only[] = {
    { .on = SCENE_EVENT_GO, .switch_to = SCENE_ONLY, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_ONLY] = { m_Only, 1 },
};

int main(void)
{
    Scene_Init(
        &(SCENE_FLOW) {
            .edges = m_Edges,
            .scene_count = SCENE_COUNT,
            .first = SCENE_ONLY,
        },
        &g_HeapAllocator);
    return EXIT_SUCCESS;
}
