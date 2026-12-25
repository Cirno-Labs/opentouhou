#include "tests/th05/fakes/opening.h"

#include "th05/scenes/opening.h"

#include <string.h>

RESULT OpeningAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->font = font;
    return OK;
}

RESULT SelectAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT HighScoresAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    HIGH_SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->font = font;
    return OK;
}

RESULT NameEntryAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, NAME_ENTRY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT DialogueAssets_Load(
    [[maybe_unused]] VFS *const files,
    [[maybe_unused]] const TEXT_FONT *const font,
    [[maybe_unused]] const ALLOCATOR *const allocator,
    DIALOGUE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    return OK;
}

static void M_Update(void)
{
}

static void M_End(const SCENE next)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};

RESULT CutsceneAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

void CutsceneAssets_LayOut(CUT_SCRIPT *const script)
{
}

const TEXT_GLYPH *CutsceneAssets_GetCell(const CUT_COMMAND *const command)
{
    static const TEXT_GLYPH cell = { .advance = 16 };
    return &cell;
}

int32_t CutsceneAssets_GetWordWidth(
    const CUT_SCRIPT *const script, const int32_t first)
{
    return 0;
}

RESULT AllCastAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ALL_CAST_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT StaffRollAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT VerdictAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, VERDICT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}
