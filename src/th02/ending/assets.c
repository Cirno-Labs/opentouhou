#include "th02/assets/sprites.h"
#include "th02/ending/images.h"
#include "th02/ending/render.h"
#include "th02/ending/text.h"

#include <string.h>

static RESULT M_Text(
    VFS *const files, const char *const path, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_TEXT_SCRIPT *const story,
    ENDING_TEXT_SCRIPT *const verdict)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    RESULT result = Scripts_LoadEndingStory(&reader, font, allocator, story);
    if (IS_OK(result)) {
        Reader_Seek(&reader, 0);
        READER titles;
        result = Vfs_Open(files, "end3.txt", VFS_STREAM, &titles);
        if (IS_OK(result)) {
            result = Scripts_LoadEndingVerdict(
                &reader, &titles, font, allocator, verdict);
            Reader_Close(&titles);
        }
    }
    Reader_Close(&reader);
    return result;
}

static RESULT M_Load(
    VFS *const files, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    MUST(Scripts_LoadEndingLabels(font, allocator, &out->labels));
    MUST(EndingRender_LoadRevealMasks(files, &out->masks));
    static const char *const paths[ENDING_STORY_COUNT] = { "end1.txt",
                                                           "end2.txt" };
    for (size_t i = 0; i < ENDING_STORY_COUNT; i++) {
        MUST(M_Text(
            files, paths[i], font, allocator, &out->story[i],
            &out->verdict[i]));
    }
    MUST(Sprites_LoadEndingTitles(
        files, allocator, &out->title, out->title_palette));
    MUST(Sprites_LoadGaiji(files, VFS_STREAM, &out->gaiji));
    return Pictures_LoadEnding(files, allocator, &out->images);
}

RESULT EndingAssets_Load(
    VFS *const files, const DRAW_TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, font, allocator, out);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}
