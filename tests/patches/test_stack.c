#include "patches/stack.h"
#include "patches/strings.h"
#include "tests/patches/patch_builder.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/string.h"

#include <string.h>

static PATCH_FILE_KIND M_Classify(
    [[maybe_unused]] const void *const data, const char *const name)
{
    if (Str_EndsWith(name, ".png")) {
        return PATCH_FILE_IGNORED;
    }
    return PATCH_FILE_DATA;
}

static const PATCH_GAME m_Game = {
    .build = "v1.02h",
    .layout = PATCH_LAYOUT_FLAT,
    .classify = M_Classify,
};

static PATCH_STACK *M_Open(const char *const dir, const char *const disabled)
{
    const PATCH_CHOICE choice = { .enabled = true, .disabled = disabled };
    PATCH_STACK *stack = nullptr;
    CHECK(Result_Log(
        Patch_OpenStack(dir, "th06", &m_Game, &choice, &stack),
        LOG_LEVEL_ERROR));
    return stack;
}

// Returns the ids of the stack, in order, joined by ','. Mem_Free releases
// the text.
static char *M_Order(const PATCH_STACK *const stack)
{
    char *order = Str_Dup("");
    for (int32_t i = 0; i < Patch_GetCount(stack); i++) {
        char *const next = Str_Format(
            "%s%s%s", order, i == 0 ? "" : ",", Patch_Get(stack, i)->name);
        Mem_Free(order);
        order = next;
    }
    return order;
}

static void M_CheckOrder(
    const char *const dir, const char *const expected,
    const char *const disabled)
{
    PATCH_STACK *const stack = M_Open(dir, disabled);
    char *const order = M_Order(stack);
    CHECK_EQ_STR(order, expected);
    Mem_Free(order);
    Patch_CloseStack(stack);
}

TEST(a_missing_folder_gives_an_empty_stack)
{
    char *const dir = TestDir_Prepare("missing");
    char *const missing = TestDir_Join(dir, "nothing");
    PATCH_STACK *const stack = M_Open(missing, nullptr);
    CHECK(stack != nullptr);
    CHECK_EQ_INT(Patch_GetCount(stack), 0);
    Patch_CloseStack(stack);
    Mem_Free(missing);
    Mem_Free(dir);
}

TEST(dependencies_apply_first)
{
    char *const dir = TestDir_Prepare("dependencies");
    PatchBuilder_AddPatch(
        dir, "en", "language = en\nneeds = base_tsa script_latin\n");
    PatchBuilder_AddPatch(dir, "script_latin", "needs = zz\n");
    PatchBuilder_AddPatch(dir, "zz", "");
    PatchBuilder_AddPatch(dir, "base_tsa", "");
    M_CheckOrder(dir, "base_tsa,zz,script_latin,en", nullptr);
    Mem_Free(dir);
}

TEST(unrelated_patches_apply_in_name_order)
{
    char *const dir = TestDir_Prepare("name_order");
    PatchBuilder_AddPatch(dir, "b", "");
    PatchBuilder_AddPatch(dir, "a-b", "");
    PatchBuilder_AddPatch(dir, "B", "");
    M_CheckOrder(dir, "B,a-b,b", nullptr);
    Mem_Free(dir);
}

TEST(a_missing_dependency_leaves_out_the_patch_and_its_dependents)
{
    char *const dir = TestDir_Prepare("missing_dependency");
    PatchBuilder_AddPatch(dir, "needs", "needs = gone\n");
    PatchBuilder_AddPatch(dir, "top", "needs = needs\n");
    PatchBuilder_AddPatch(dir, "fine", "");
    M_CheckOrder(dir, "fine", nullptr);
    Mem_Free(dir);
}

TEST(a_disabled_patch_leaves_out_its_dependents)
{
    char *const dir = TestDir_Prepare("disabled");
    PatchBuilder_AddPatch(dir, "base", "");
    PatchBuilder_AddPatch(dir, "top", "needs = base\n");
    PatchBuilder_AddPatch(dir, "other", "");
    M_CheckOrder(dir, "other", "base");
    Mem_Free(dir);
}

TEST(a_patch_for_other_games_is_left_out)
{
    char *const dir = TestDir_Prepare("supported_games");
    PatchBuilder_AddPatch(dir, "th07_only", "games = th07\n");
    PatchBuilder_AddPatch(dir, "both", "games = th07 th06\n");
    PatchBuilder_AddPatch(dir, "any", "");
    M_CheckOrder(dir, "any,both", nullptr);
    Mem_Free(dir);
}

TEST(a_broken_patch_ini_is_left_out)
{
    char *const dir = TestDir_Prepare("broken");
    PatchBuilder_AddPatch(dir, "broken", "needs = ../up\n");
    PatchBuilder_AddPatch(dir, "array", "fonts = ../x\n");
    PatchBuilder_AddPatch(dir, "top", "needs = broken\n");
    PatchBuilder_AddPatch(dir, "fine", "");
    M_CheckOrder(dir, "fine", nullptr);
    Mem_Free(dir);
}

TEST(a_dependency_cycle_is_left_out)
{
    char *const dir = TestDir_Prepare("cycle");
    PatchBuilder_AddPatch(dir, "one", "needs = two\n");
    PatchBuilder_AddPatch(dir, "two", "needs = one\n");
    PatchBuilder_AddPatch(dir, "self", "needs = self\n");
    PatchBuilder_AddPatch(dir, "after", "needs = one\n");
    PatchBuilder_AddPatch(dir, "fine", "");
    M_CheckOrder(dir, "fine", nullptr);
    Mem_Free(dir);
}

TEST(a_directory_without_patch_ini_is_not_a_patch)
{
    char *const dir = TestDir_Prepare("not_a_patch");
    PatchBuilder_Write(dir, "a/empty/th06/msg1.dat", "x");
    PatchBuilder_Write(dir, "loose.txt", "x");
    PatchBuilder_AddPatch(dir, "real", "");
    M_CheckOrder(dir, "real", nullptr);
    Mem_Free(dir);
}

TEST(the_info_holds_the_title_and_directory)
{
    char *const dir = TestDir_Prepare("info");
    PatchBuilder_AddPatch(dir, "titled", "title = English language pack\n");
    PatchBuilder_AddPatch(dir, "untitled", "");
    PATCH_STACK *const stack = M_Open(dir, nullptr);
    CHECK_EQ_INT(Patch_GetCount(stack), 2);
    CHECK_EQ_STR(Patch_Get(stack, 0)->title, "English language pack");
    CHECK_EQ_STR(Patch_Get(stack, 1)->title, "untitled");
    char *const expected = Str_Format("%s/titled/", dir);
    CHECK_EQ_STR(Patch_Get(stack, 0)->dir, expected);
    Mem_Free(expected);
    Patch_CloseStack(stack);
    Mem_Free(dir);
}

TEST(the_fonts_of_a_patch_are_listed_by_their_lowercase_names)
{
    char *const dir = TestDir_Prepare("patch_fonts");
    PatchBuilder_AddPatch(dir, "fonts", "fonts = UI.ttf gone.ttf font.rom\n");
    PatchBuilder_Write(dir, "fonts/ui.TTF", "ttf");
    PatchBuilder_Write(dir, "fonts/FONT.ROM", "rom");
    PATCH_STACK *const stack = M_Open(dir, nullptr);
    CHECK_EQ_INT(Patch_GetFontCount(stack), 2);
    const PATCH_FONT *const ui = Patch_GetFont(stack, 0);
    const PATCH_FONT *const rom = Patch_GetFont(stack, 1);
    CHECK_EQ_STR(ui->name, "ui.ttf");
    CHECK_EQ_STR(rom->name, "font.rom");
    char *const text = TestDir_Read(rom->path);
    CHECK_EQ_STR(text, "rom");
    Mem_Free(text);
    Patch_CloseStack(stack);
    Mem_Free(dir);
}
