#include "tests/othpatch/main_case.h"

#include "othpatch/install.h"
#include "tests/othpatch/fake_program.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/thcrap/patch_server.h"

#include "core/base/memory.h"
#include "core/base/string.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
    #define M_SEPARATOR "\\"
#else
    #define M_SEPARATOR "/"
#endif

void MainCase_WriteIndex(const MAIN_CASE *const test)
{
    char *const text = Str_Format(
        "{\"format\": 1, \"programs\": {\"oth06\": [%s], \"othpatch\": "
        "[%s]}}",
        test->game_entries, test->othpatch_entries);
    PatchBuilder_Write(test->server, "releases.json", text);
    Mem_Free(text);
}

MAIN_CASE MainCase_PrepareBeside(
    const char *const name, const char *const beside_path)
{
    MAIN_CASE test = { .dir = TestDir_Prepare(name) };
    test.server = TestDir_Join(test.dir, "server");
    test.server_url = TestDir_FileUrl(test.server);
    test.patches = TestDir_Join(test.dir, "patches");
    test.program = TestDir_Join(test.dir, "program");
    test.repo = Str_Format("%s/thpatch/repo.js", test.server_url);
    test.releases = Str_Format("%s/releases.json", test.server_url);
    test.game_entries = Str_Dup("{\"version\": \"0.1.0\", \"files\": {}}");
    test.othpatch_entries = Str_Dup("{\"version\": \"0.1.0\", \"files\": {}}");
    test.version = "0.1.0";
    PatchBuilder_Write(test.program, Install_GetPlatform()->othpatch, "");
    MainCase_WriteIndex(&test);
    if (beside_path != nullptr) {
        FakeProgram_Write(test.program, beside_path, "th06 0.1.0\n", 0);
    }
    return test;
}

MAIN_CASE MainCase_Prepare(const char *const name)
{
    return MainCase_PrepareBeside(name, "oth06");
}

void MainCase_AddTitledPatch(
    const char *const root, const char *const repo, const char *const patch,
    const char *const title, const char *const members)
{
    char *const text = Str_Format(
        "{\"id\": \"%s\", \"title\": \"%s\"%s%s}", patch, title,
        members[0] != '\0' ? ", " : "", members);
    char *const path = Str_Format("%s/%s/patch.js", repo, patch);
    PatchBuilder_Write(root, path, text);
    Mem_Free(path);
    Mem_Free(text);
}

void MainCase_AddFiles(
    const char *const root, const char *const repo, const char *const patch,
    const char *const *const files, const int count)
{
    char *list = Str_Dup("");
    for (int i = 0; i < count; i++) {
        char *const entry = Server_Entry(files[i], files[i]);
        char *const longer =
            Str_Format("%s%s%s", list, i > 0 ? ", " : "", entry);
        Mem_Free(entry);
        Mem_Free(list);
        list = longer;
        Server_AddFile(root, repo, patch, files[i], files[i]);
    }
    char *const text = Str_Format("{%s}", list);
    Server_AddFile(root, repo, patch, "files.js", text);
    Mem_Free(text);
    Mem_Free(list);
}

void MainCase_AddNetwork(const MAIN_CASE *const test)
{
    const char *const neighbors[] = { "nmlgc" };
    Server_AddRepo(
        test->server, "thpatch", neighbors, 1,
        "\"lang_en\": \"English language pack\", \"lang_de\": \"German "
        "language pack\", \"tool\": \"\"");
    Server_AddRepo(test->server, "nmlgc", nullptr, 0, "\"base\": \"\"");
    const char *const packs[] = { "lang_en", "lang_de" };
    const char *const titles[] = { "English", "German" };
    for (int i = 0; i < 2; i++) {
        MainCase_AddTitledPatch(
            test->server, "thpatch", packs[i], titles[i],
            "\"dependencies\": [\"nmlgc/base\"]");
        char *const file = Str_Format("th06/%s.jdiff", packs[i]);
        const char *const files[] = { file };
        MainCase_AddFiles(test->server, "thpatch", packs[i], files, 1);
        Mem_Free(file);
    }
    MainCase_AddTitledPatch(test->server, "nmlgc", "base", "Base patch", "");
    const char *const files[] = { "base.js", "th06/base.js" };
    MainCase_AddFiles(test->server, "nmlgc", "base", files, 2);
}

int MainCase_Run(MAIN_CASE *const test, const int count, ...)
{
    char *argv[16] = {
        "othpatch", "--dir",      test->patches,  "--repo",
        test->repo, "--releases", test->releases,
    };
    int argc = 7;
    va_list args;
    va_start(args, count);
    for (int i = 0; i < count; i++) {
        argv[argc++] = va_arg(args, char *);
    }
    va_end(args);
    FILE *in = nullptr;
    if (test->answer != nullptr) {
        in = tmpfile();
        fputs(test->answer, in);
        rewind(in);
    }
    FILE *const out = tmpfile();
    const int code = Main_Run(
        argc, argv, test->version, test->program, in, out, test->terminal);
    if (in != nullptr) {
        fclose(in);
    }
    const long size = ftell(out);
    rewind(out);
    Mem_Free(test->output);
    test->output = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(test->output, 1, (size_t)size, out) == (size_t)size);
    fclose(out);
    return code;
}

// Returns text with each "%1$s" replaced by the config.ini of the test,
// each "%2$s" by its patches folder and each "%3$s" by the size of its
// game package. Mem_Free releases the text.
static char *M_Expand(const MAIN_CASE *const test, const char *const text)
{
    char *const config = Str_Format(
        "%s" M_SEPARATOR "userdata" M_SEPARATOR "config.ini", test->program);
    char *expanded = Str_Dup(text);
    const char *const keys[] = { "%1$s", "%2$s", "%3$s" };
    const char *const values[] = { config, test->patches, test->package_size };
    for (int k = 0; k < 3; k++) {
        const char *found;
        while ((found = strstr(expanded, keys[k])) != nullptr) {
            char *const longer = Str_Format(
                "%.*s%s%s", (int)(found - expanded), expanded, values[k],
                found + strlen(keys[k]));
            Mem_Free(expanded);
            expanded = longer;
        }
    }
    Mem_Free(config);
    return expanded;
}

void MainCase_CheckOutput(const MAIN_CASE *const test, const char *const text)
{
    char *const expanded = M_Expand(test, text);
    if (strstr(test->output, expanded) == nullptr) {
        TEST_FAIL("output has no \"%s\":\n%s", expanded, test->output);
    }
    Mem_Free(expanded);
}

void MainCase_CheckNoOutput(const MAIN_CASE *const test, const char *const text)
{
    if (strstr(test->output, text) != nullptr) {
        TEST_FAIL("output has \"%s\":\n%s", text, test->output);
    }
}

void MainCase_CheckAll(const MAIN_CASE *const test, const char *const text)
{
    char *const expected = M_Expand(test, text);
    CHECK_EQ_STR(test->output, expected);
    Mem_Free(expected);
}

void MainCase_Close(MAIN_CASE *const test)
{
    Mem_Free(test->output);
    Mem_Free(test->othpatch_entries);
    Mem_Free(test->game_entries);
    Mem_Free(test->releases);
    Mem_Free(test->repo);
    Mem_Free(test->program);
    Mem_Free(test->patches);
    Mem_Free(test->server_url);
    Mem_Free(test->server);
    Mem_Free(test->dir);
}
