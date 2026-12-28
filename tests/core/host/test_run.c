// fileno, dup and dup2 are POSIX, which strict C23 hides.
#define _POSIX_C_SOURCE 200809L

#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host/sdl.h"
#include "core/host/sdl/files.h"
#include "core/io/file.h"
#include "core/os/log_file.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static const char *const m_DataFiles[] = { "first.dat", "second.dat" };

static const GAME_DESC m_Desc = {
    .id = "test",
    .title = "Test",
    .version = "0",
    .data_files = m_DataFiles,
    .data_file_count = 2,
};

TEST(missing_data_folder_names_the_first_data_file)
{
    char *const dir = TestDir_Prepare("missing_data_folder");
    char *const data_dir = TestDir_Join(dir, "missing");
    char *const user_dir = TestDir_Join(dir, "user");
    CHECK(Result_Log(File_MakeDir(user_dir), LOG_LEVEL_ERROR));
    char *argv[] = {
        "test", "--data", data_dir, "--user-dir", user_dir, nullptr,
    };
    CHECK_EQ_INT(SdlHost_Init(&m_Desc, 5, argv), SDL_HOST_FAILURE);
    // Windows keeps the log file locked until SdlHost_Quit closes it.
    char *const path = Str_Dup(LogFile_GetPath());
    SdlHost_Quit();
    char *const log = TestDir_Read(path);
    CHECK(log != nullptr && strstr(log, "first.dat: ") != nullptr);
    Mem_Free(log);
    Mem_Free(path);
    Mem_Free(user_dir);
    Mem_Free(data_dir);
    Mem_Free(dir);
}

TEST(a_bare_path_is_the_data_folder)
{
    char *const dir = TestDir_Prepare("bare_path");
    char *const data_dir = TestDir_Join(dir, "missing");
    char *const user_dir = TestDir_Join(dir, "user");
    CHECK(Result_Log(File_MakeDir(user_dir), LOG_LEVEL_ERROR));
    char *argv[] = { "test", data_dir, "--user-dir", user_dir, nullptr };
    CHECK_EQ_INT(SdlHost_Init(&m_Desc, 4, argv), SDL_HOST_FAILURE);
    CHECK_EQ_STR(SdlHost_GetFolders()->data_dir, data_dir);
    SdlHost_Quit();
    Mem_Free(user_dir);
    Mem_Free(data_dir);
    Mem_Free(dir);
}

TEST(a_bare_path_cannot_go_with_data)
{
    FILE *const log = tmpfile();
    CHECK(log != nullptr);
    Log_SetFile(log);
    char *argv[] = { "test", "--data", "one", "two", nullptr };
    CHECK_EQ_INT(SdlHost_Init(&m_Desc, 4, argv), SDL_HOST_FAILURE);
    SdlHost_Quit();
    Log_SetFile(nullptr);
    char text[512] = "";
    rewind(log);
    CHECK(fread(text, 1, sizeof(text) - 1, log) > 0);
    fclose(log);
    CHECK(strstr(text, "--data cannot go with <data>") != nullptr);
}

// Writes a zip of the game's data files into a program folder of its own.
// Returns the data folder that SdlHost_FindData picks there, with --data set
// to data_dir, or not given when data_dir is nullptr. The caller frees it.
static char *M_FindDataBesideZip(
    const char *const name, const char *const data_dir)
{
    char *const dir = TestDir_Prepare(name);
    char *const zip_path = TestDir_Join(dir, "game.zip");
    const ZIP_BUILDER_ENTRY entries[] = {
        { "Game/first.dat", "a", 1, 0, false },
        { "Game/second.dat", "b", 1, 0, false },
    };
    ZIP_BUILDER_ARCHIVE zip = ZipBuilder_Build(entries, 2);
    TestDir_Write(zip_path, zip.data, zip.size);
    char *const user_dir = TestDir_Join(dir, "user");
    const FOLDERS_INPUT input = {
        .exe_dir = dir,
        .data_dir = data_dir,
        .user_dir = user_dir,
    };
    CHECK(Result_Log(SdlHost_FindFolders(&input, "test"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(SdlHost_FindData(&m_Desc), LOG_LEVEL_ERROR));
    char *const found = Str_Dup(SdlHost_GetFolders()->data_dir);
    SdlHost_CloseFiles();
    Mem_Free(user_dir);
    Mem_Free(zip.data);
    Mem_Free(zip_path);
    Mem_Free(dir);
    return found;
}

TEST(the_one_zip_beside_the_program_is_the_data_folder)
{
    char *const found = M_FindDataBesideZip("zip_beside", nullptr);
    CHECK(Str_EndsWith(found, "game.zip"));
    Mem_Free(found);
}

TEST(data_given_skips_the_search_beside_the_program)
{
    char *const found = M_FindDataBesideZip("zip_beside_given", "elsewhere");
    CHECK_EQ_STR(found, "elsewhere");
    Mem_Free(found);
}

typedef struct {
    bool fast;
    const char *name;
} M_GAME_ARGS;

static const ARG_OPTION m_GameOptions[] = {
    ARG_FLAG_OF(M_GAME_ARGS, "--fast", fast, "run the game fast"),
    ARG_STRING_OF(
        M_GAME_ARGS, "--name", name, "<name>", "name the game", ARG_REQUIRED),
};

static M_GAME_ARGS m_GameArgs;

static const ARG_TABLE m_GameTable = ARG_TABLE_OF(m_GameOptions, &m_GameArgs);

static const GAME_DESC m_GameDesc = {
    .id = "test",
    .title = "Test",
    .version = "0",
    .data_files = m_DataFiles,
    .data_file_count = 2,
    .options = &m_GameTable,
};

TEST(a_games_options_are_parsed_beside_the_hosts)
{
    char *const dir = TestDir_Prepare("game_options");
    char *const data_dir = TestDir_Join(dir, "missing");
    char *const user_dir = TestDir_Join(dir, "user");
    CHECK(Result_Log(File_MakeDir(user_dir), LOG_LEVEL_ERROR));
    char *argv[] = {
        "test",   "--data", data_dir, "--fast", "--user-dir",
        user_dir, "--name", "flower", nullptr,
    };
    CHECK_EQ_INT(SdlHost_Init(&m_GameDesc, 8, argv), SDL_HOST_FAILURE);
    SdlHost_Quit();
    CHECK(m_GameArgs.fast);
    CHECK_EQ_STR(m_GameArgs.name, "flower");
    Mem_Free(user_dir);
    Mem_Free(data_dir);
    Mem_Free(dir);
}

// Runs SdlHost_Init with arg and a user folder of its own, as the test may
// run without a home. Returns what it printed to stdout, which the caller
// frees.
static char *M_InitPrinting(
    const char *const name, const char *const arg,
    SDL_HOST_STATUS *const status)
{
    char *const dir = TestDir_Prepare(name);
    char *const path = TestDir_Join(dir, "stdout.txt");
    char *const user_dir = TestDir_Join(dir, "user");
    CHECK(Result_Log(File_MakeDir(user_dir), LOG_LEVEL_ERROR));
    char *argv[] = { "test", "--user-dir", user_dir, (char *)arg, nullptr };
    fflush(stdout);
    const int saved = dup(fileno(stdout));
    // Binary, so that Windows writes \n as it is.
    const bool redirected = freopen(path, "wb", stdout) != nullptr;
    *status = SdlHost_Init(&m_GameDesc, 4, argv);
    SdlHost_Quit();
    fflush(stdout);
    dup2(saved, fileno(stdout));
    close(saved);
    setvbuf(stdout, nullptr, _IONBF, 0);
    CHECK(redirected);
    char *const text = TestDir_Read(path);
    Mem_Free(user_dir);
    Mem_Free(path);
    Mem_Free(dir);
    return text != nullptr ? text : Str_Dup("");
}

TEST(help_lists_a_games_options_with_the_hosts)
{
    SDL_HOST_STATUS status;
    char *const help = M_InitPrinting("game_help", "--help", &status);
    CHECK_EQ_INT(status, SDL_HOST_SUCCESS);
    CHECK(strstr(help, "--data") != nullptr);
    CHECK(strstr(help, "--fast") != nullptr);
    CHECK(strstr(help, "--name <name>") != nullptr);
    Mem_Free(help);
}

TEST(version_needs_no_required_game_option)
{
    SDL_HOST_STATUS status;
    char *const version = M_InitPrinting("game_version", "--version", &status);
    CHECK_EQ_INT(status, SDL_HOST_SUCCESS);
    CHECK_EQ_STR(version, "test 0\n");
    Mem_Free(version);
}
