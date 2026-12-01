#include "th03/screens/scores.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Scores_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    Fake_Called("Scores_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Scores_Begin(
    const SCORES_ASSETS *const assets, HIGH_SCORES *const scores,
    const SESSION *const session, WAIT_CLOCK *const clock)
{
    Fake_Called("Scores_Begin");
}

SCORES_EVENTS Scores_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Scores_Update");
    return fake_Screens.scores;
}
