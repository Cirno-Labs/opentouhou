#include "tests/th11/th11_loading.h"

#include "tests/th11/th11_anm_builder.h"

#include "core/base/memory.h"

static void M_AddScript(
    ANM_BUILDER_ANM *const anm, const int32_t id, const int32_t sprite,
    const bool random)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t alpha = 255;
    const uint32_t color[] = { 255, 255, 255 };
    const uint32_t sprite_arg = (uint32_t)sprite;
    AnmBuilder_Instr(anm, script, 3, 0, 0, &sprite_arg, 1);
    AnmBuilder_Instr(anm, script, 51, 0, 0, &alpha, 1);
    AnmBuilder_Instr(anm, script, 52, 0, 0, color, 3);
    if (random) {
        const uint32_t args[] = { 10000, 1000 };
        AnmBuilder_Instr(anm, script, 40, 0, 1, args, 2);
    }
    AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
    if (id == 81) {
        // The primary composite turns red on the interrupt each load sends.
        const uint32_t interrupt = 2;
        const uint32_t red[] = { 7, 0, 0 };
        AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
        AnmBuilder_Instr(anm, script, 52, 0, 0, red, 3);
        AnmBuilder_Instr(anm, script, 63, 0, 0, nullptr, 0);
    }
    AnmBuilder_End(anm, script);
}

static void M_WriteSpriteFile(
    ANM_BUILDER *const builder, const char *const directory,
    const char *const path, const int32_t script, const bool random)
{
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(builder, 1024, 16, "@");
    for (int32_t i = 0; i < 288; i++) {
        AnmBuilder_AddSprite(anm, i, (float)i, 0, 8, 8);
    }
    for (int32_t i = 0; i < script; i++) {
        const int32_t s = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_End(anm, s);
    }
    M_AddScript(anm, script, 0, random);
    if (script == 16) {
        for (int32_t i = 17; i <= 18; i++) {
            const int32_t footer = AnmBuilder_BeginScript(anm, i);
            AnmBuilder_Instr(anm, footer, 1, 3200, 0, nullptr, 0);
            const uint32_t interrupt = 1;
            AnmBuilder_Instr(anm, footer, 64, 0, 0, &interrupt, 1);
            AnmBuilder_Instr(anm, footer, 1, 0, 0, nullptr, 0);
            AnmBuilder_End(anm, footer);
        }
    }
    AnmBuilder_WriteFile(builder, directory, path);
}

static void M_WriteTitleFile(
    ANM_BUILDER *const builder, const char *const directory,
    const char *const path, const int32_t count)
{
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *anm = nullptr;
    for (int32_t i = 0; i < count; i++) {
        if (i % ANM_BUILDER_MAX_SCRIPTS == 0) {
            anm = AnmBuilder_Add(builder, 16, 16, "@");
        }
        const int32_t script = AnmBuilder_BeginScript(anm, i);
        AnmBuilder_Instr(anm, script, 1, 3200, 0, nullptr, 0);
        const uint32_t interrupt = 1;
        AnmBuilder_Instr(anm, script, 64, 0, 0, &interrupt, 1);
        AnmBuilder_Instr(anm, script, 1, 0, 0, nullptr, 0);
        AnmBuilder_End(anm, script);
    }
    AnmBuilder_WriteFile(builder, directory, path);
}

void Th11Loading_WriteFiles(const char *const directory)
{
    ANM_BUILDER *const builder = Mem_Alloc(sizeof(*builder));
    M_WriteSpriteFile(builder, directory, "sig.anm", 0, true);
    M_WriteSpriteFile(builder, directory, "ascii.anm", 16, true);
    M_WriteSpriteFile(builder, directory, "front.anm", 0, false);
    M_WriteSpriteFile(builder, directory, "bullet.anm", 0, false);
    AnmBuilder_Init(builder);
    ANM_BUILDER_ANM *const base = AnmBuilder_Add(builder, 640, 480, "@");
    for (int32_t i = 0; i < 81; i++) {
        const int32_t script = AnmBuilder_BeginScript(base, i);
        AnmBuilder_End(base, script);
    }
    AnmBuilder_Add(builder, 640, 480, "@");
    ANM_BUILDER_ANM *const primary = AnmBuilder_Add(builder, 640, 480, "@R");
    AnmBuilder_AddSprite(primary, 0, 0, 0, 640, 480);
    M_AddScript(primary, 81, 0, true);
    ANM_BUILDER_ANM *const secondary = AnmBuilder_Add(builder, 640, 480, "@R");
    AnmBuilder_AddSprite(secondary, 1, 0, 0, 640, 480);
    M_AddScript(secondary, 82, 1, true);
    AnmBuilder_WriteFile(builder, directory, "text.anm");
    M_WriteTitleFile(builder, directory, "title.anm", 144);
    M_WriteTitleFile(builder, directory, "title_v.anm", 1);
    Mem_Free(builder);
}
