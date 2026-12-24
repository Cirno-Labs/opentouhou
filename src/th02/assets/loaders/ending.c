#include "th02/assets/loaders/ending.h"

#include "th02/assets/loaders/sprite_assets.h"

#include "core/base/memory.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

static const char *const m_StoryPaths[ENDING_STORY_COUNT] = {
    "end1.txt",
    "end2.txt",
};

static RESULT M_LoadRevealMasks(
    VFS *const files, ENDING_REVEAL_MASKS *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *verdict;
    size_t verdict_size;
    MUST(SpriteSheet_Load(
        files, "verdict.bmp", 16, 16, &g_HeapAllocator, &verdict,
        &verdict_size));
    RESULT result = OK;
    if (verdict_size != ENDING_REVEAL_STEPS * 16 * 2) {
        result = FAIL("Invalid verdict.bmp size");
    } else {
        for (size_t step = 0; step < ENDING_REVEAL_STEPS; step++) {
            for (size_t y = 0; y < 16; y++) {
                const uint16_t left = verdict[(step * 16 + y) * 2];
                const uint16_t right = verdict[(step * 16 + y) * 2 + 1];
                out->rows[step][y] = (uint16_t)(left << 8) | right;
            }
        }
    }
    Mem_Free(verdict);
    return result;
}

static RESULT M_LoadText(
    VFS *const files, const char *const path, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_TEXT_SCRIPT *const story,
    ENDING_TEXT_SCRIPT *const verdict)
{
    static const char titles_path[] = "end3.txt";
    TEXT_OVERLAY *story_overlay = nullptr;
    TEXT_OVERLAY *titles_overlay = nullptr;
    READER reader = {};
    READER titles = {};
    RESULT result =
        TextOverlay_Load(files, path, &g_HeapAllocator, &story_overlay);
    if (IS_OK(result)) {
        result = TextOverlay_Load(
            files, titles_path, &g_HeapAllocator, &titles_overlay);
    }
    if (IS_OK(result)) {
        result = Vfs_Open(files, path, VFS_STREAM, &reader);
    }
    if (IS_OK(result)) {
        result = Scripts_LoadEndingStory(
            &reader, story_overlay, font, allocator, story);
    }
    if (IS_OK(result)) {
        result = Vfs_Open(files, titles_path, VFS_STREAM, &titles);
    }
    if (IS_OK(result)) {
        Reader_Seek(&reader, 0);
        result = Scripts_LoadEndingVerdict(
            &reader, &titles, titles_overlay, font, allocator, verdict);
    }
    Reader_Close(&titles);
    Reader_Close(&reader);
    TextOverlay_Free(titles_overlay);
    TextOverlay_Free(story_overlay);
    return result;
}

static RESULT M_LoadAll(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    MUST(Scripts_LoadEndingLabels(font, allocator, &out->labels));
    MUST(M_LoadRevealMasks(files, &out->masks));
    for (size_t i = 0; i < ENDING_STORY_COUNT; i++) {
        MUST(M_LoadText(
            files, m_StoryPaths[i], font, allocator, &out->story[i],
            &out->verdict[i]));
    }
    MUST(SpriteAssets_LoadEndingTitles(
        files, allocator, &out->title, out->title_palette));
    MUST(SpriteAssets_LoadGaiji(files, VFS_STREAM, out->gaiji));
    return Pictures_LoadEnding(files, allocator, &out->images);
}

RESULT EndingAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_LoadAll(files, font, allocator, out);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}
