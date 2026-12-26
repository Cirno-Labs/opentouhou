#include "replay/harness/backend.h"
#include "replay/harness/case.h"
#include "replay/harness/script.h"

#include "core/base/string.h"
#include "core/io/reader.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    const char *role;
    const char *case_path;
    const char *game_dir;
    const char *out_dir;
    const char *script;
    ARG_ITEMS files;
    const char *note;
    const char *shots;
    const char *against_dir;
    bool headless;
    bool fast;
    bool system_fonts;
    bool live;
    bool pinned_clock;
    const char *cycles;
    const char *mods;
    const char *patches_dir;
    const char *thcrap_dir;
    const char *thcrap_config;
    const char *calcs;
    const char *ring;
    const char *stored;
    const char *ring_out;
    int32_t tolerance;
    int32_t max_pairs;
    bool stop_at_first;
    int32_t dump_draws;
} M_ARGS;

static const ARG_OPTION m_Options[] = {
    ARG_STRING_OF(
        M_ARGS, "role", role, "capture|replay", "what the run does",
        ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "case", case_path, "<case>",
        "the case file that a capture writes and a replay reads", ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "--data", game_dir, "<dir>", "the game's directory",
        ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "--out", out_dir, "<dir>", "the output directory",
        ARG_REQUIRED),
    ARG_STRING_OF(
        M_ARGS, "--script", script, "<file>", "a capture's input script"),
    ARG_LIST_OF(
        M_ARGS, "--file", files, "<file>=<path>",
        "a capture stages file at path among the game's files"),
    ARG_STRING_OF(M_ARGS, "--note", note, "<text>", "a capture's note"),
    ARG_STRING_OF(
        M_ARGS, "--shots", shots, "<frames>",
        "screenshot frames, such as 21345 or 0,100,every:300, or "
        "@file with such frames; a lockstep replay compares only these"),
    ARG_STRING_OF(
        M_ARGS, "--against", against_dir, "<dir>",
        "a replay compares its screenshots with this earlier run's"),
    ARG_FLAG_OF(
        M_ARGS, "--headless", headless, "draw nothing and take no screenshots"),
    ARG_FLAG_OF(
        M_ARGS, "--fast", fast,
        "draw only the frames just before each screenshot"),
    ARG_FLAG_OF(
        M_ARGS, "--system-fonts", system_fonts,
        "a native replay also opens the system's installed fonts"),
    ARG_FLAG_OF(M_ARGS, "--live", live, "a capture records a person's play"),
    ARG_FLAG_OF(
        M_ARGS, "--pinned-clock", pinned_clock,
        "a capture pins a dosbox run's clock where its script does not say"),
    ARG_STRING_OF(
        M_ARGS, "--cycles", cycles, "<n>",
        "the cycles that the case or script sets, which a dosbox run's "
        "launcher writes into dosbox-x.conf"),
    ARG_STRING_OF(
        M_ARGS, "--mods", mods, "<ids>",
        "a capture loads these thcrap patches where its script does not say, "
        "ids <repo>/<patch> separated by commas"),
    ARG_STRING_OF(
        M_ARGS, "--patches", patches_dir, "<dir>",
        "the folder of the patches of the mods, <dir>/<repo>/<patch>/"),
    ARG_STRING_OF(
        M_ARGS, "--thcrap", thcrap_dir, "<dir>",
        "a retail run's thcrap folder, which holds bin/thcrap.dll"),
    ARG_STRING_OF(
        M_ARGS, "--thcrap-config", thcrap_config, "<file>",
        "a retail run's thcrap run configuration of the mods"),
    ARG_STRING_OF(
        M_ARGS, "--calcs", calcs, "<file>",
        "a native replay runs the calcs that the original skipped as it "
        "loaded at the frames that this file lists, as FRAME CALCS lines; "
        "any other replay writes the calcs that it skipped there"),
    ARG_STRING_OF(
        M_ARGS, "--ring", ring, "<file>",
        "a lockstep replay shares its frames with another run of the case "
        "through this file: a native run compares, any other publishes"),
    ARG_STRING_OF(
        M_ARGS, "--stored", stored, "<dir>",
        "a native replay compares the frames of its shots, as a lockstep "
        "replay does, with another run's screenshots in <dir>/shots/, such "
        "as the original's"),
    ARG_STRING_OF(
        M_ARGS, "--ring-out", ring_out, "<dir>",
        "a comparing run writes the other run's frame of each pair that "
        "differs into <dir>/shots/"),
    ARG_INT_OF(
        M_ARGS, "--tolerance", tolerance, "<n>",
        "a lockstep pair differs where one channel differs by more than n",
        .fallback.integer = 1),
    ARG_INT_OF(
        M_ARGS, "--max-pairs", max_pairs, "<n>",
        "a lockstep replay writes at most n pairs that differ, the first and "
        "the strongest, and counts the rest; 0 writes them all",
        .fallback.integer = 100),
    ARG_FLAG_OF(
        M_ARGS, "--stop-at-first", stop_at_first,
        "a lockstep replay ends at its first pair that differs"),
    ARG_INT_OF(
        M_ARGS, "--dump-draws", dump_draws, "<frame>",
        "write each draw of this frame, which must draw, to draws.txt in "
        "the output directory",
        .fallback.integer = -1),
};

static const ARG_RULE m_Rules[] = {
    { ARG_EXCLUSIVE, { "--script", "--live" } },
    { ARG_EXCLUSIVE, { "--live", "--headless" } },
    { ARG_EXCLUSIVE, { "--live", "--fast" } },
    { ARG_EXCLUSIVE, { "--headless", "--fast" } },
    { ARG_EXCLUSIVE, { "--headless", "--shots" } },
    { ARG_REQUIRES, { "--thcrap", "--thcrap-config" } },
    { ARG_REQUIRES, { "--thcrap-config", "--thcrap" } },
    { ARG_EXCLUSIVE, { "--ring", "--against" } },
    { ARG_EXCLUSIVE, { "--ring", "--calcs" } },
    { ARG_EXCLUSIVE, { "--ring", "--headless" } },
    { ARG_EXCLUSIVE, { "--ring", "--stored" } },
    { ARG_EXCLUSIVE, { "--stored", "--against" } },
    { ARG_REQUIRES, { "--stored", "--shots" } },
    { ARG_REQUIRES_ANY, { "--ring-out", "--ring", "--stored" } },
    { ARG_REQUIRES_ANY, { "--tolerance", "--ring", "--stored" } },
    { ARG_REQUIRES_ANY, { "--max-pairs", "--ring", "--stored" } },
    { ARG_REQUIRES_ANY, { "--stop-at-first", "--ring", "--stored" } },
};

// Reads one item of a screenshot list into out.
static RESULT M_ReadShot(const char *const item, SHOTS *const out)
{
    uint32_t frame;
    if (Str_StartsWith(item, "every:")) {
        FAIL_IF(
            !Str_ParseU32(item + 6, &out->every) || out->every == 0,
            "bad screenshot interval %s", item);
    } else {
        FAIL_IF(!Str_ParseU32(item, &frame), "bad screenshot frame %s", item);
        Array_Append(&out->frames, frame);
    }
    return OK;
}

// Reads the items of text, separated by commas or white space, with '#'
// comments to the end of the line. Changes text.
static RESULT M_ReadShotList(char *text, SHOTS *const out)
{
    for (char *line; (line = Script_NextLine(&text)) != nullptr;) {
        for (char *item = strtok(line, ", \t\r"); item != nullptr;
             item = strtok(nullptr, ", \t\r")) {
            MUST(M_ReadShot(item, out));
        }
    }
    return OK;
}

// Reads a --shots spec: a list, or @FILE that holds one.
static RESULT M_ReadShots(
    const char *const spec, ARENA *const arena, SHOTS *const out)
{
    Array_Create(&out->frames, Arena_Allocator(arena));
    out->every = 0;
    out->spec = spec;
    if (spec == nullptr || spec[0] == '\0') {
        return OK;
    }
    if (spec[0] != '@') {
        return M_ReadShotList(Str_DupWith(Arena_Allocator(arena), spec), out);
    }
    READER reader;
    MUST(Reader_OpenFile(&reader, spec + 1));
    size_t size;
    char *const text =
        Reader_ReadCString(&reader, Arena_Allocator(arena), &size);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read);
    return Result_Prefix(M_ReadShotList(text, out), "%s", spec + 1);
}

static RESULT M_ParseFiles(
    const ARG_SCHEMA *const schema, const ARG_ITEMS *const items,
    ARENA *const arena, RUN *const run)
{
    for (size_t i = 0; i < items->count; i++) {
        char *const copy = Str_DupWith(Arena_Allocator(arena), items->items[i]);
        char *const sep = strrchr(copy, '=');
        if (sep == nullptr || sep == copy || sep[1] == '\0') {
            return Args_Fail(
                schema, "--file %s is not FILE=PATH", items->items[i]);
        }
        *sep = '\0';
        run->files[run->file_count++] =
            (RUN_FILE) { .file = copy, .path = sep + 1 };
    }
    return OK;
}

RESULT Run_Parse(
    const char *const program, const int argc, char *const argv[],
    ARENA *const arena, RUN *const out, bool *const help)
{
    const ARG_SCHEMA schema = ARG_SCHEMA_OF(
        program, "Runs a game under the replay harness.", m_Options,
        ARG_RULES(m_Rules));
    M_ARGS args;
    MUST(Args_Parse(&schema, argc, argv, &args, help));
    if (*help) {
        Args_PrintHelp(&schema, stdout);
        return OK;
    }
    RUN run = {
        .case_path = args.case_path,
        .game_dir = args.game_dir,
        .out_dir = args.out_dir,
        .script = args.script,
        .note = args.note,
        .against_dir = args.against_dir,
        .headless = args.headless,
        .fast = args.fast,
        .system_fonts = args.system_fonts,
        .live = args.live,
        .pinned_clock = args.pinned_clock,
        .cycles = args.cycles,
        .mods = args.mods,
        .patches_dir = args.patches_dir,
        .thcrap_dir = args.thcrap_dir,
        .thcrap_config = args.thcrap_config,
        .calcs_path = args.calcs,
        .ring_path = args.ring,
        .stored_dir = args.stored,
        .ring_out_dir = args.ring_out,
        .tolerance = (uint8_t)args.tolerance,
        .max_pairs = (uint32_t)args.max_pairs,
        .stop_at_first = args.stop_at_first,
        .dump_draws = args.dump_draws >= 0,
        .dump_frame = args.dump_draws >= 0 ? (uint32_t)args.dump_draws : 0,
    };
    if (args.tolerance < 0 || args.tolerance > 255) {
        return Args_Fail(&schema, "the tolerance is 0 to 255");
    }
    if (args.max_pairs < 0) {
        return Args_Fail(&schema, "the most pairs are 0 or more");
    }
    if (args.dump_draws < -1) {
        return Args_Fail(&schema, "the dumped frame is 0 or more");
    }
    if (strcmp(args.role, "capture") == 0) {
        run.role = RUN_CAPTURE;
        if (run.script == nullptr && !run.live) {
            return Args_Fail(&schema, "a capture takes --script or --live");
        }
        if (run.against_dir != nullptr || run.ring_path != nullptr
            || run.stored_dir != nullptr || run.calcs_path != nullptr) {
            return Args_Fail(
                &schema,
                "a capture takes no --against, --ring, --stored or --calcs");
        }
        MUST(M_ParseFiles(&schema, &args.files, arena, &run));
    } else if (strcmp(args.role, "replay") == 0) {
        run.role = RUN_REPLAY;
        if (run.script != nullptr || run.live || args.files.count > 0
            || run.note != nullptr) {
            return Args_Fail(
                &schema, "a replay takes its script and files from its case");
        }
    } else {
        return Args_Fail(&schema, "the role is capture or replay");
    }
    MUST(M_ReadShots(args.shots, arena, &run.shots));
    *out = run;
    return OK;
}
