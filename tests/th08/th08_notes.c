#include "tests/th08/th08_notes.h"

#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_fonts.h"
#include "th08/engine_config.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/gfx/draw.h"
#include "core/text/font.h"
#include "stg/note.h"

void Th08Notes_Start(const char *const more)
{
    char *const text = Str_Format(
        "{text_layout: {"
        "  byte_grid_advance: false, measure_at_sprite_scale: false,"
        "}, notes: {"
        "  enabled: true, font_weight: 700, reference_width: 1280,"
        "  reference_height: 960, region_left: 864, region_top: 664,"
        "  region_width: 384, region_height: 264,"
        "}, %s}",
        more);
    TestEngineFile_Load(EngineConfig_Load, text);
    Mem_Free(text);
    TestFonts_UseBuiltin();
    CHECK(Result_Log(Font_Init(), LOG_LEVEL_ERROR));
    Note_Init(&g_EngineConfig->notes, g_EngineConfig->text.font);
}

void Th08Notes_Stop(void)
{
    Note_Shutdown();
    Font_Shutdown();
    EngineConfig_Free();
}

bool Th08Notes_Shows(void)
{
    Gfx_BeginTick((GFX_COLOR) {});
    Note_Draw();
    Gfx_EndTick();
    return GfxRecorder_QuadCount() == 1;
}
