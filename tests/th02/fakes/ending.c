#include "th02/scenes/ending.h"

#include "tests/th02/fakes/fake.h"
#include "th02/program.h"

#include <string.h>

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Ending_Begin");
    g_Program.run.ending_program = true;
    return OK;
}

// Hands over to the score entry when the test returns 1 for Ending_Update.
static void M_Update(void)
{
    Fake_Called("Ending_Update");
    if (Fake_GetReturn("Ending_Update", 0) != 0) {
        Scene_Request(SCENE_SCORE_ENTRY);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
