#include "tests/th08/th08_patch_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/patch_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/test_fonts.h"
#include "th08/data.h"
#include "th08/strings.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/gfx/draw.h"
#include "core/patch.h"
#include "core/text/font.h"
#include "stg/note.h"
#include "stg/translation.h"

static PATCH_STACK *m_Patches;

void PatchSetup_Start(
    const char *const directory, const PATCH_SETUP_FILE *const files,
    const int32_t count)
{
    char *const patches = TestDir_Join(directory, "patches");
    PatchBuilder_AddPatch(patches, "nmlgc/base_tsa", "{}");
    PatchBuilder_Write(
        patches, "nmlgc/base_tsa/global.js",
        "{tlnotes: {reference_resolution: [1280, 960], "
        "region_topleft: [864, 664], region_size: [384, 264]}}");
    PatchBuilder_AddPatch(patches, "a/lang", "{}");
    for (int32_t i = 0; i < count; i++) {
        char *const path = Str_Format("a/lang/th08/%s", files[i].path);
        PatchBuilder_Write(patches, path, files[i].content);
        Mem_Free(path);
    }
    m_Patches = nullptr;
    CHECK(Result_Log(
        Patch_OpenStack(patches, "th08", &g_PatchGame, nullptr, &m_Patches),
        LOG_LEVEL_ERROR));
    Mem_Free(patches);
    Data_SetPatches(m_Patches);
    Translation_Init(m_Patches, &g_TranslationGame);
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Font_Init(), LOG_LEVEL_ERROR));
    Note_Init(m_Patches);
}

void PatchSetup_Stop(void)
{
    Note_Shutdown();
    Font_Shutdown();
    Translation_Shutdown();
    Patch_CloseStack(m_Patches);
    m_Patches = nullptr;
}

bool PatchSetup_NoteShows(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Note_Draw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount() == 1;
}
