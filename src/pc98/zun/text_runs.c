#include "pc98/zun/text_runs.h"

#include "pc98/zun/glyphs.h"

#include <string.h>

void TextRuns_Init(TEXT_RUNS *const runs, const TEXT_OVERLAY *const overlay)
{
    *runs = (TEXT_RUNS) { .overlay = overlay };
}

bool TextRuns_AtStart(const TEXT_RUNS *const runs)
{
    return !runs->in_run;
}

RESULT TextRuns_Begin(
    TEXT_RUNS *const runs, const char *const key,
    const TEXT_RUN_COMPILE compile, void *const user)
{
    runs->in_run = true;
    const char *text = TextOverlay_Find(runs->overlay, key);
    runs->replacing = text != nullptr;
    if (text == nullptr) {
        return OK;
    }
    size_t remaining = strlen(text);
    while (remaining > 0) {
        const size_t size = Glyphs_CharacterSize(text, remaining);
        MUST(compile(user, text, size));
        text += size;
        remaining -= size;
    }
    return OK;
}

void TextRuns_End(TEXT_RUNS *const runs)
{
    if (runs->in_run) {
        runs->ended++;
        runs->in_run = false;
        runs->replacing = false;
    }
}
