#include "replay/recorder/runner.h"

#include "replay/harness/case.h"
#include "replay/recorder/host.h"
#include "replay/recorder/session.h"
#include "replay/recorder/steps.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/args.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host/null.h"
#include "core/io/path.h"
#include "core/io/reader.h"

#include <stdio.h>
#include <string.h>

#define M_ARENA_SIZE (64 * 1024 * 1024)

typedef struct {
    const char *data;
    const char *out;
    const char *plan;
    const char *text;
} M_ARGS;

static const ARG_OPTION m_Options[] = {
    ARG_STRING_OF(
        M_ARGS, "--data", data, "<dir>", "the game's directory", ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "--out", out, "<file>", "the file that save writes",
        ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "--plan", plan, "<file>",
        "the plan to run, or a case whose plan attachment to run"),
    ARG_STRING_OF(
        M_ARGS, "--text", text, "<text>", "the plan's text", ARG_SHORT("-e")),
};

static const ARG_RULE m_Rules[] = {
    { ARG_EXCLUSIVE, { "--plan", "--text" } },
};

static const RECORDER_STEP_KIND *const m_Kinds[] = {
    &g_RecorderEnter,  &g_RecorderFile,   &g_RecorderLose,  &g_RecorderRpy,
    &g_RecorderSearch, &g_RecorderSet,    &g_RecorderWait,  &g_RecorderTap,
    &g_RecorderSave,   &g_RecorderUnlock, &g_RecorderInput,
};

// Reads the plan attachment of the case in archive into out, and every
// attachment into files, all from arena.
static RESULT M_ReadCasePlan(
    const RECORDER_GAME *const game, ARCHIVE *const archive, ARENA *const arena,
    char **const out, RECORDER_PLAN_FILES *const files)
{
    ZIP_ENTRY ini;
    MUST(Case_ReadEntry(archive, "case.ini", &ini));
    READER reader;
    Reader_OpenBuffer(&reader, ini.data, ini.size, "case.ini");
    CASE_MANIFEST manifest = {};
    const RESULT result =
        Case_ReadManifest(&reader, game->harness, arena, &manifest);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        strcmp(manifest.game, game->harness->id) != 0, "the case is for %s",
        manifest.game);
    ZIP_ENTRY plan;
    MUST(Case_ReadAttachment(archive, &manifest, "plan", &plan));
    *out = Arena_Alloc(arena, plan.size + 1);
    memcpy(*out, plan.data, plan.size);
    (*out)[plan.size] = '\0';
    const size_t count = manifest.attachment_count;
    RECORDER_PLAN_FILE *const attachments =
        Arena_AllocArrZ(arena, count > 0 ? count : 1, sizeof(*attachments));
    for (size_t i = 0; i < count; i++) {
        const char *const name = manifest.attachments[i].name;
        char *const entry = Str_Format("attach/%s", name);
        ZIP_ENTRY data = {};
        const RESULT read = Case_ReadEntry(archive, entry, &data);
        Mem_Free(entry);
        MUST(read);
        void *const copy = Arena_Alloc(arena, data.size > 0 ? data.size : 1);
        memcpy(copy, data.data, data.size);
        attachments[i] = (RECORDER_PLAN_FILE) { name, copy, data.size };
    }
    *files = (RECORDER_PLAN_FILES) {
        .attachments = attachments,
        .attachment_count = count,
    };
    return OK;
}

// Reads the plan's text from --plan or -e into out, and gives the files
// that it names, all from arena.
static RESULT M_ReadPlan(
    const RECORDER_GAME *const game, const M_ARGS *const args,
    ARENA *const arena, char **const out, RECORDER_PLAN_FILES *const files)
{
    if (args->text != nullptr) {
        *out = Str_DupWith(Arena_Allocator(arena), args->text);
        return OK;
    }
    FAIL_IF(args->plan == nullptr, "give --plan or -e");
    READER file;
    MUST(Reader_OpenFile(&file, args->plan));
    if (!Str_EndsWith(args->plan, ".othtc")) {
        size_t size;
        *out = Reader_ReadCString(&file, Arena_Allocator(arena), &size);
        const RESULT result = Reader_Result(&file);
        Reader_Close(&file);
        const char *const name = Path_GetName(args->plan);
        char *const dir = Str_DupWith(Arena_Allocator(arena), args->plan);
        dir[name - args->plan] = '\0';
        files->dir = dir[0] != '\0' ? dir : nullptr;
        return Result_Prefix(result, "%s", args->plan);
    }
    ARCHIVE *archive;
    MUST(Archive_Open(&g_ZipFormat, &file, Arena_Allocator(arena), &archive));
    const RESULT result = M_ReadCasePlan(game, archive, arena, out, files);
    Archive_Close(archive);
    return Result_Prefix(result, "%s", args->plan);
}

static RESULT M_Play(
    const RECORDER_GAME *const game, const M_ARGS *const args,
    const RECORDER_PLAN *const plan)
{
    BOT bot;
    MUST(Bot_Load(&bot, game->bot_ini, game->input_schema));
    RECORDER_SESSION *session = nullptr;
    const RECORDER_SESSION_FILES files = { args->data, args->out };
    RESULT result = RecorderSession_Create(game, &bot, &files, &session);
    for (size_t i = 0; IS_OK(result) && i < plan->step_count; i++) {
        const RECORDER_PLAN_STEP *const step = &plan->steps[i];
        result = Result_Prefix(
            step->kind->play(session, step, step->args), "line %d", step->line);
    }
    if (IS_OK(result)) {
        const RECORDER_STATE state = game->sample();
        printf(
            "played %d frames, %s, %d setbacks, score",
            RecorderSession_GetFrame(session),
            state.ended ? "ended" : "not ended", state.setbacks);
        for (int32_t i = 0; i < state.score.count; i++) {
            const long long value = (long long)state.score.values[i];
            printf("%s%lld", i == 0 ? " " : "/", value);
        }
        printf("\n");
    }
    RecorderSession_Destroy(session);
    return result;
}

static RESULT M_Main(const RECORDER_GAME *const game, const M_ARGS *const args)
{
    ARENA arena;
    Arena_Create(&arena, "recorder plan", M_ARENA_SIZE);
    char *text = nullptr;
    RECORDER_PLAN_FILES files = {};
    RECORDER_PLAN plan = {};
    RESULT result = M_ReadPlan(game, args, &arena, &text, &files);
    if (IS_OK(result)) {
        result = RecorderPlan_Parse(
            text, game, &files, m_Kinds, ARRAY_SIZE(m_Kinds), &arena, &plan);
    }
    if (IS_OK(result)) {
        RecorderHost_Use();
        NullHost_SetInputSchema(game->input_schema);
        result = M_Play(game, args, &plan);
        NullHost_CloseFiles();
        // The schema belongs to the caller and may not outlive this run.
        NullHost_SetInputSchema(nullptr);
    }
    Arena_Free(&arena);
    return result;
}

int Recorder_Main(
    const RECORDER_GAME *const game, const int argc, char **const argv)
{
    const ARG_SCHEMA schema = ARG_SCHEMA_OF(
        game->program, "Plays a run by a plan and saves it.", m_Options,
        ARG_RULES(m_Rules));
    M_ARGS args;
    bool help;
    if (!Result_Log(
            Args_Parse(&schema, argc, argv, &args, &help), LOG_LEVEL_ERROR)) {
        return 1;
    }
    if (help) {
        Args_PrintHelp(&schema, stdout);
        return 0;
    }
    return Result_Log(M_Main(game, &args), LOG_LEVEL_ERROR) ? 0 : 1;
}
