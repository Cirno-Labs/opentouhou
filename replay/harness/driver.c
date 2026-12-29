#include "replay/harness/backend.h"
#include "replay/harness/case.h"
#include "replay/harness/compare.h"
#include "replay/harness/frame_ring.h"
#include "replay/harness/staged.h"

#include "core/archive/formats/zip.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/image.h"
#include "core/ini.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/vfs.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Holds a whole case: one that chains several full runs writes tens of
// MiB of inputs.txt, through a buffer that grows by doubling.
#define M_ARENA_SIZE (256 * 1024 * 1024)
#define M_PROGRESS_FRAMES 600
// Bound a lockstep run's wait for the other run: before its first frame,
// which covers the start of a game under Wine, and after it.
#define M_RING_START_MS 120000
#define M_RING_STALL_MS 10000

// Holds what a comparing lockstep run found: the frames it compared, the
// pairs that differ, and over them the first frame, the largest
// difference of one channel, the pixels and their bounds. pairs holds
// the ones it wrote, up to the run's max_pairs: the first, then the
// strongest. different holds every frame that differs.
typedef struct {
    IMAGE run;
    IMAGE other;
} M_KEPT_PAIR;

// Holds one frame that differs, for frames.tsv.
typedef struct {
    SHOT_DIFF diff;
    SHOT_BOX box;
} M_DIFFERENT_FRAME;

typedef struct {
    uint32_t frames;
    uint32_t different_frames;
    uint32_t first_different_frame;
    ARRAY(SHOT_DIFF) pairs;
    ARRAY(M_KEPT_PAIR) kept;
    ARRAY(M_DIFFERENT_FRAME) different;
    uint8_t max_delta;
    int64_t pixels;
    SHOT_BOX box;
} M_LOCKSTEP;

// Holds the calcs that the original skipped in one frame.
typedef struct {
    uint32_t frame;
    uint32_t calcs;
} M_FRAME_CALCS;

struct DRIVER {
    const PORT *port;
    const RUN *run;
    const char *backend;
    const HARNESS_GAME *game;
    ARENA arena;
    // Holds inputs.txt of the case.
    SCRIPT script;
    // Holds what a capture played and showed, for its inputs.txt.
    SCRIPT recorded;
    CASE_MANIFEST manifest;
    // Holds the options that the run takes and a capture writes.
    BACKEND_OPTIONS backend_options;
    // Holds the staging steps of a capture, for its manifest.
    ARRAY(STAGE_STEP) steps;
    // Holds the entry of each step, named files/NAME.
    ARRAY(ZIP_ENTRY) entries;
    // Holds the port's files, then those of the steps.
    ARRAY(STAGED_FILE) staged;
    WRITER state_out;
    STATE_WRITER *state;
    READER state_in;
    STATE_READER *expected;
    STATE_COMPARE *compare;
    // Holds the columns, then the choices, of the last row.
    uint32_t *row;
    uint32_t frame;
    // Holds the pad buttons that a live capture last read.
    uint32_t live_pad;
    uint32_t rows;
    uint32_t shots;
    STATE_DIFF diff;
    uint32_t different_choices;
    uint32_t different_shots;
    // Holds what view pairing could not do, when the run drew.
    bool has_pair_stats;
    GFX_PAIR_STATS pair_stats;
    // Links a lockstep run to the other run, or is nullptr.
    FRAME_RING *ring;
    // Counts the calcs that a publishing run skipped since its last frame.
    uint32_t skipped_calcs;
    // Holds the calcs of calcs_path by frame: those that a native replay
    // runs, in frame order, with the next one to run at next_calcs, or
    // those that any other replay skipped, which frame_calcs counts for
    // the current frame.
    ARRAY(M_FRAME_CALCS) calcs;
    int32_t next_calcs;
    uint32_t frame_calcs;
    // Holds the other run's frame of a comparing run, which
    // Driver_StartFrame receives and Driver_EndFrame compares and releases.
    IMAGE other;
    bool has_other;
    // Tells that a lockstep run ends early: the other run ended, or
    // --stop-at-first met a pair that differs.
    bool lockstep_over;
    M_LOCKSTEP lockstep;
    // Holds the audio events of this run, when the port records them.
    ARRAY(AUDIO_EVENT) audio;
    // Holds audio.txt of the case, or nullptr when it has none.
    const AUDIO_EVENT *expected_audio;
    size_t expected_audio_count;
    // Counts the leading events of the run that match the case's. The
    // first that differs, when audio_differs, is at this index in both.
    size_t matched_audio;
    bool audio_differs;
};

static char *M_Join(
    ARENA *const arena, const char *const dir, const char *const name)
{
    return Path_Join(Arena_Allocator(arena), dir, name);
}

static bool M_SameText(const char *const a, const char *const b)
{
    return (a == nullptr) == (b == nullptr)
        && (a == nullptr || strcmp(a, b) == 0);
}

static const char *M_Or(const char *const text)
{
    return text != nullptr ? text : "";
}

static RESULT M_ReadScript(DRIVER *const driver, const ZIP_ENTRY *const entry)
{
    READER reader;
    Reader_OpenBuffer(&reader, entry->data, entry->size, entry->name);
    const RESULT result = Script_Read(&reader, driver->game, &driver->script);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ReadFile(
    DRIVER *const driver, const char *const path, ZIP_ENTRY *const out)
{
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Arena_Alloc(&driver->arena, size);
    Reader_ReadBytes(&reader, data, size);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    *out = (ZIP_ENTRY) { .name = path, .data = data, .size = size };
    return result;
}

static RESULT M_CheckCase(const DRIVER *const driver)
{
    const CASE_MANIFEST *const manifest = &driver->manifest;
    FAIL_IF(
        strcmp(manifest->game, driver->game->id) != 0,
        "the case is of %s, not %s", manifest->game, driver->game->id);
    FAIL_IF(
        !M_SameText(manifest->game_version, driver->game->version),
        "the case is of %s %s, not %s; capture it again", manifest->game,
        M_Or(manifest->game_version), driver->game->version);
    FAIL_IF(
        manifest->columns_version != driver->game->columns_version,
        "the case has columns version %u, %s has %u; capture it again",
        manifest->columns_version, driver->game->id,
        driver->game->columns_version);
    return OK;
}

static void M_AddStaged(
    DRIVER *const driver, const STAGE_STEP *const step,
    const ZIP_ENTRY *const entry)
{
    Array_Append(
        &driver->staged,
        ((STAGED_FILE) {
            .path = step->path,
            .data = entry->data,
            .size = entry->size,
        }));
}

// Reads the entry of each step of the case.
static RESULT M_ReadSteps(DRIVER *const driver, ARCHIVE *const archive)
{
    const CASE_MANIFEST *const manifest = &driver->manifest;
    for (size_t i = 0; i < manifest->step_count; i++) {
        ZIP_ENTRY entry;
        MUST(Case_ReadEntry(archive, manifest->steps[i].source, &entry));
        M_AddStaged(driver, &manifest->steps[i], &entry);
    }
    return OK;
}

// Reads each file of a capture into the entry files/NAME, NAME being the
// file's own name, and makes a step that stages it at its path.
static RESULT M_ReadFiles(DRIVER *const driver)
{
    ARENA *const arena = &driver->arena;
    const RUN *const run = driver->run;
    for (size_t i = 0; i < run->file_count; i++) {
        const RUN_FILE *const file = &run->files[i];
        const char *const source =
            M_Join(arena, "files", Path_GetName(file->file));
        for (int32_t j = 0; j < driver->entries.count; j++) {
            FAIL_IF(
                strcmp(driver->entries.items[j].name, source) == 0,
                "two files are named %s", source);
        }
        const STAGE_STEP step = { .source = source, .path = file->path };
        MUST(Case_CheckStep(&step));
        ZIP_ENTRY entry;
        MUST(M_ReadFile(driver, file->file, &entry));
        entry.name = source;
        Array_Append(&driver->entries, entry);
        Array_Append(&driver->steps, step);
        M_AddStaged(driver, &step, &entry);
    }
    return OK;
}

// Reads audio.txt of the case, when it has one and the port records audio.
static RESULT M_ReadAudio(DRIVER *const driver, ARCHIVE *const archive)
{
    if (driver->port->audio == nullptr
        || Archive_Find(archive, "audio.txt") == nullptr) {
        return OK;
    }
    ZIP_ENTRY entry;
    MUST(Case_ReadEntry(archive, "audio.txt", &entry));
    READER reader;
    Reader_OpenBuffer(&reader, entry.data, entry.size, "audio.txt");
    AUDIO_EVENT *events;
    size_t count;
    const RESULT result =
        AudioEvents_Read(&reader, &driver->arena, &events, &count);
    Reader_Close(&reader);
    MUST(result);
    driver->expected_audio = events;
    driver->expected_audio_count = count;
    return OK;
}

static RESULT M_ReadCase(DRIVER *const driver, ARCHIVE *const archive)
{
    ARENA *const arena = &driver->arena;
    ZIP_ENTRY manifest;
    ZIP_ENTRY inputs;
    ZIP_ENTRY state;
    MUST(Case_ReadEntry(archive, "case.ini", &manifest));
    READER reader;
    Reader_OpenBuffer(&reader, manifest.data, manifest.size, "case.ini");
    RESULT result =
        Case_ReadManifest(&reader, driver->game, arena, &driver->manifest);
    Reader_Close(&reader);
    MUST(result);
    MUST(M_CheckCase(driver));
    MUST(Case_ReadEntry(archive, "inputs.txt", &inputs));
    MUST(M_ReadScript(driver, &inputs));
    MUST(M_ReadSteps(driver, archive));
    MUST(Case_CheckAttachments(archive, &driver->manifest));
    MUST(M_ReadAudio(driver, archive));
    MUST(Case_ReadEntry(archive, "state.bin", &state));
    Reader_OpenBuffer(&driver->state_in, state.data, state.size, "state.bin");
    driver->expected = State_OpenReader(
        &driver->state_in, driver->game, driver->manifest.rows);
    driver->compare = Compare_OpenState(driver->expected, driver->game, arena);
    return OK;
}

static RESULT M_OpenReplay(DRIVER *const driver)
{
    READER file;
    MUST(Reader_OpenFile(&file, driver->run->case_path));
    ARCHIVE *archive;
    MUST(Archive_Open(
        &g_ZipFormat, &file, Arena_Allocator(&driver->arena), &archive));
    const RESULT result = M_ReadCase(driver, archive);
    Archive_Close(archive);
    return result;
}

// Fails when work/ in the output directory holds files: the game would read
// an earlier run's saves and settings there.
static RESULT M_CheckWork(DRIVER *const driver)
{
    char *const work = M_Join(&driver->arena, driver->run->out_dir, "work");
    if (!File_Exists(work)) {
        return OK;
    }
    FILE_LIST list;
    const RESULT result = File_ListDir(work, &g_HeapAllocator, &list);
    const int32_t count = list.count;
    File_FreeList(&list);
    MUST(result);
    FAIL_IF(count != 0, "%s holds files of an earlier run", work);
    return OK;
}

// Takes the backend options of the case, or of a capture's script, with
// --pinned-clock pinning a clock and --mods setting mods that they leave
// unset, and checks that --cycles gives the cycles that they set.
static RESULT M_ResolveBackendOptions(DRIVER *const driver)
{
    const RUN *const run = driver->run;
    BACKEND_OPTIONS options = run->role == RUN_REPLAY
        ? driver->manifest.backend_options
        : driver->script.backend_options;
    if (run->pinned_clock) {
        FAIL_IF(
            options.clock == BACKEND_CLOCK_EMULATED
                || (run->role == RUN_REPLAY
                    && options.clock == BACKEND_CLOCK_UNSET),
            "--pinned-clock: the %s runs on the emulated clock",
            run->role == RUN_REPLAY ? "case" : "script");
        options.clock = BACKEND_CLOCK_PINNED;
    }
    if (run->mods != nullptr) {
        if (options.mods[0] == '\0') {
            MUST(Script_SetBackendOption(&options, "patches", run->mods));
        }
        FAIL_IF(
            strcmp(options.mods, run->mods) != 0,
            "--mods %s: the %s runs with mods %s", run->mods,
            run->role == RUN_REPLAY ? "case" : "script", options.mods);
    }
    BACKEND_OPTIONS cycles = {};
    if (run->cycles != nullptr) {
        MUST(Script_SetBackendOption(&cycles, "cycles", run->cycles));
    }
    FAIL_IF(
        strcmp(options.cycles, cycles.cycles) != 0,
        "--cycles %s: the %s sets cycles %s",
        run->cycles != nullptr ? run->cycles : "missing",
        run->role == RUN_REPLAY ? "case" : "script",
        options.cycles[0] != '\0' ? options.cycles : "none");
    FAIL_IF(
        options.mods[0] != '\0' && run->patches_dir == nullptr,
        "the %s runs with mods %s: give their folder with --patches",
        run->role == RUN_REPLAY ? "case" : "capture", options.mods);
    driver->backend_options = options;
    return OK;
}

static bool M_IsNative(const DRIVER *const driver)
{
    return strcmp(driver->backend, "native") == 0;
}

// Tells whether the run compares its frames with another run's: a
// native run with a ring or stored frames.
static bool M_Compares(const DRIVER *const driver)
{
    const RUN *const run = driver->run;
    return (run->ring_path != nullptr || run->stored_dir != nullptr)
        && M_IsNative(driver);
}

// Reads the calcs of each frame from calcs_path, which a native replay
// runs: lines of FRAME CALCS in frame order.
static RESULT M_ReadCalcs(DRIVER *const driver)
{
    const char *const path = driver->run->calcs_path;
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    size_t size;
    char *text =
        Reader_ReadCString(&reader, Arena_Allocator(&driver->arena), &size);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read);
    for (char *line; (line = Script_NextLine(&text)) != nullptr;) {
        const char *const frame = strtok(line, " \t\r");
        if (frame == nullptr) {
            continue;
        }
        const char *const calcs = strtok(nullptr, " \t\r");
        M_FRAME_CALCS item = {};
        FAIL_IF(
            calcs == nullptr || strtok(nullptr, " \t\r") != nullptr
                || !Str_ParseU32(frame, &item.frame)
                || !Str_ParseU32(calcs, &item.calcs),
            "%s: a line is not FRAME CALCS", path);
        const int32_t count = driver->calcs.count;
        FAIL_IF(
            count > 0 && driver->calcs.items[count - 1].frame >= item.frame,
            "%s: frame %" PRIu32 " is not after the one before", path,
            item.frame);
        Array_Append(&driver->calcs, item);
    }
    return OK;
}

// Makes the directories of a lockstep run's pairs and maps the file that
// it shares with the other run, if any: a native run compares, any other
// publishes.
static RESULT M_OpenLockstep(DRIVER *const driver)
{
    const RUN *const run = driver->run;
    const bool compares = M_Compares(driver);
    if (compares) {
        MUST(File_MakeDir(M_Join(&driver->arena, run->out_dir, "xor")));
        MUST(File_MakeDir(M_Join(&driver->arena, run->out_dir, "delta")));
        if (run->ring_out_dir != nullptr) {
            MUST(File_MakeDir(run->ring_out_dir));
            MUST(File_MakeDir(
                M_Join(&driver->arena, run->ring_out_dir, "shots")));
        }
    }
    Array_Create(&driver->lockstep.pairs, Arena_Allocator(&driver->arena));
    Array_Create(&driver->lockstep.kept, &g_HeapAllocator);
    Array_Create(&driver->lockstep.different, &g_HeapAllocator);
    if (run->ring_path == nullptr) {
        return OK;
    }
    const FRAME_RING_LIMITS limits = {
        .start_ms = M_RING_START_MS,
        .stall_ms = M_RING_STALL_MS,
    };
    return FrameRing_Open(
        run->ring_path, compares ? FRAME_RING_READER : FRAME_RING_WRITER,
        driver->game->width, driver->game->height, limits, &driver->ring);
}

static RESULT M_Open(DRIVER *const driver)
{
    MUST(M_CheckWork(driver));
    const RUN *const run = driver->run;
    if (run->role == RUN_REPLAY) {
        MUST(M_OpenReplay(driver));
    } else {
        if (!run->live) {
            ZIP_ENTRY script;
            MUST(M_ReadFile(driver, run->script, &script));
            MUST(M_ReadScript(driver, &script));
            if (driver->script.description != nullptr) {
                driver->recorded.description =
                    Str_Dup(driver->script.description);
            }
        }
        MUST(M_ReadFiles(driver));
    }
    MUST(M_ResolveBackendOptions(driver));
    MUST(File_MakeDir(run->out_dir));
    if (run->role == RUN_REPLAY || run->shots.every != 0
        || run->shots.frames.count > 0) {
        char *const shots = M_Join(&driver->arena, run->out_dir, "shots");
        MUST(File_MakeDir(shots));
    }
    if (run->ring_path != nullptr || M_Compares(driver)) {
        MUST(M_OpenLockstep(driver));
    }
    Array_Create(&driver->calcs, Arena_Allocator(&driver->arena));
    Array_Create(&driver->audio, Arena_Allocator(&driver->arena));
    if (run->calcs_path != nullptr && M_IsNative(driver)) {
        MUST(M_ReadCalcs(driver));
    }
    Writer_OpenBuffer(&driver->state_out, &g_HeapAllocator, "state.bin");
    driver->state = State_OpenWriter(&driver->state_out, driver->game);
    return OK;
}

RESULT Driver_Open(
    const PORT *const port, const RUN *const run, const char *const backend,
    DRIVER **const out)
{
    DRIVER *const driver = Mem_Alloc(sizeof(*driver));
    *driver = (DRIVER) {
        .port = port,
        .run = run,
        .backend = backend,
        .game = port->game,
    };
    Arena_Create(&driver->arena, "harness driver", M_ARENA_SIZE);
    Array_Create(&driver->script.inputs, &g_HeapAllocator);
    Array_Create(&driver->script.pads, &g_HeapAllocator);
    Array_Create(&driver->script.keys, &g_HeapAllocator);
    Array_Create(&driver->script.fps, &g_HeapAllocator);
    Array_Create(&driver->script.dates, &g_HeapAllocator);
    Array_Create(&driver->script.clocks, &g_HeapAllocator);
    Array_Create(&driver->script.starts, &g_HeapAllocator);
    Array_Create(&driver->recorded.inputs, &g_HeapAllocator);
    Array_Create(&driver->recorded.pads, &g_HeapAllocator);
    Array_Create(&driver->recorded.keys, &g_HeapAllocator);
    Array_Create(&driver->recorded.fps, &g_HeapAllocator);
    Array_Create(&driver->recorded.dates, &g_HeapAllocator);
    Array_Create(&driver->recorded.clocks, &g_HeapAllocator);
    Array_Create(&driver->recorded.starts, &g_HeapAllocator);
    Array_Create(&driver->steps, Arena_Allocator(&driver->arena));
    Array_Create(&driver->entries, Arena_Allocator(&driver->arena));
    Array_Create(&driver->staged, Arena_Allocator(&driver->arena));
    Array_AppendSlice(&driver->staged, port->files, (int32_t)port->file_count);
    driver->row = Arena_AllocArrZ(
        &driver->arena, port->game->column_count + port->game->choice_count,
        sizeof(uint32_t));
    const RESULT result = M_Open(driver);
    if (!IS_OK(result)) {
        bool differs;
        Result_Ignore(Driver_Close(driver, false, &differs));
        return result;
    }
    *out = driver;
    return OK;
}

const STAGED_FILE *Driver_Staged(
    const DRIVER *const driver, size_t *const count)
{
    *count = (size_t)driver->staged.count;
    return driver->staged.items;
}

void Driver_MountStaged(const DRIVER *const driver, VFS *const vfs)
{
    Vfs_MountSource(
        vfs, "",
        Staged_CreateSource(driver->staged.items, (size_t)driver->staged.count),
        INT32_MAX - 1);
}

RESULT Driver_MountWork(DRIVER *const driver, VFS *const vfs)
{
    char *const work = M_Join(&driver->arena, driver->run->out_dir, "work");
    MUST(File_MakeDir(work));
    return Vfs_MountDir(vfs, "", work, INT32_MAX, true);
}

const char *Driver_Mods(const DRIVER *const driver)
{
    return driver->backend_options.mods;
}

bool Driver_IsClockPinned(const DRIVER *const driver)
{
    return driver->backend_options.clock == BACKEND_CLOCK_PINNED;
}

const START_VALUE *Driver_Starts(
    const DRIVER *const driver, size_t *const count)
{
    if (driver->run->role == RUN_REPLAY) {
        *count = driver->manifest.start_count;
        return driver->manifest.starts;
    }
    *count = (size_t)driver->script.starts.count;
    return driver->script.starts.items;
}

uint32_t Driver_Buttons(DRIVER *const driver, const uint32_t held)
{
    const uint32_t buttons = driver->run->live
        ? held
        : Script_Buttons(&driver->script, driver->frame);
    if (driver->run->role == RUN_CAPTURE) {
        Script_RecordButtons(&driver->recorded, driver->frame, buttons);
    }
    return buttons;
}

uint32_t Driver_PadButtons(DRIVER *const driver, const uint32_t held)
{
    if (driver->run->live) {
        driver->live_pad = held;
        return held;
    }
    return Script_PadButtons(&driver->script, driver->frame);
}

uint16_t Driver_Key(const DRIVER *const driver)
{
    return driver->run->live ? 0 : Script_Key(&driver->script, driver->frame);
}

FPS Driver_Fps(DRIVER *const driver, const FPS measured)
{
    if (driver->run->role == RUN_REPLAY) {
        return Script_Fps(&driver->script, driver->frame);
    }
    Script_RecordFps(&driver->recorded, driver->frame, measured);
    return measured;
}

uint32_t Driver_Date(DRIVER *const driver, const uint32_t measured)
{
    const uint32_t scripted = Script_Date(&driver->script, driver->frame);
    if (driver->run->role == RUN_REPLAY) {
        return scripted;
    }
    const uint32_t date = scripted != 0 ? scripted : measured;
    Script_RecordDate(&driver->recorded, driver->frame, date);
    return date;
}

void Driver_RecordClock(
    DRIVER *const driver, const uint32_t key, const uint64_t microseconds)
{
    if (driver->run->role == RUN_CAPTURE) {
        Script_RecordClock(&driver->recorded, driver->frame, key, microseconds);
    }
}

bool Driver_Clock(
    const DRIVER *const driver, const uint32_t key, uint64_t *const out)
{
    const SCRIPT *const script =
        driver->run->role == RUN_CAPTURE ? &driver->recorded : &driver->script;
    return Script_Clock(script, driver->frame, key, out);
}

const SCRIPT_CLOCK *Driver_Clocks(
    const DRIVER *const driver, size_t *const count)
{
    const SCRIPT *const script =
        driver->run->role == RUN_CAPTURE ? &driver->recorded : &driver->script;
    return Script_Clocks(script, driver->frame, count);
}

void Driver_SkipCalc(DRIVER *const driver)
{
    driver->skipped_calcs++;
    driver->frame_calcs++;
}

// Loads the stored frame of the current frame into driver->other.
static RESULT M_LoadStored(DRIVER *const driver)
{
    const char *const path = Compare_ShotPath(
        Arena_Allocator(&driver->arena), driver->run->stored_dir, "shots",
        driver->frame);
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    const RESULT decoded =
        Image_Decode(&reader, &g_HeapAllocator, &driver->other);
    Reader_Close(&reader);
    MUST(decoded, "%s", path);
    if (driver->other.width != driver->game->width
        || driver->other.height != driver->game->height) {
        Image_Free(&driver->other);
        return FAIL(
            "%s is not %dx%d", path, driver->game->width, driver->game->height);
    }
    driver->has_other = true;
    return OK;
}

// Receives the other run's next frame into driver->other, with the calcs
// that it skipped before it, or loads it from the stored frames, which
// come with none.
static RESULT M_ReceiveOther(
    DRIVER *const driver, uint32_t *const skipped_calcs)
{
    if (driver->ring == nullptr) {
        *skipped_calcs = 0;
        return M_LoadStored(driver);
    }
    bool ended = false;
    MUST(
        FrameRing_Receive(driver->ring, &driver->other, skipped_calcs, &ended));
    FAIL_IF(ended, "the other run ended first");
    driver->has_other = true;
    return OK;
}

// A sampled run meets the other run only on the frames that it compares,
// so the calcs skipped in between reach it with the next of those frames.
RESULT Driver_StartFrame(DRIVER *const driver)
{
    const PORT *const port = driver->port;
    const bool runs_calcs =
        driver->run->calcs_path != nullptr && M_IsNative(driver);
    if (runs_calcs && driver->next_calcs < driver->calcs.count
        && driver->calcs.items[driver->next_calcs].frame == driver->frame) {
        const uint32_t calcs = driver->calcs.items[driver->next_calcs].calcs;
        driver->next_calcs++;
        if (calcs > 0 && port->run_skipped_calcs != nullptr) {
            port->run_skipped_calcs(port->context, calcs);
        }
    }
    if (driver->ring == nullptr || !M_Compares(driver)
        || !Driver_WantsShot(driver)) {
        return OK;
    }
    uint32_t skipped_calcs = 0;
    MUST(
        M_ReceiveOther(driver, &skipped_calcs), "frame %" PRIu32,
        driver->frame);
    if (skipped_calcs > 0 && port->run_skipped_calcs != nullptr) {
        port->run_skipped_calcs(port->context, skipped_calcs);
    }
    return OK;
}

static bool M_SameAudio(const AUDIO_EVENT *const a, const AUDIO_EVENT *const b)
{
    return a->frame == b->frame && a->kind == b->kind && a->arg == b->arg
        && strcmp(a->track, b->track) == 0;
}

// Compares event, the run's next one, with the case's next one.
static void M_CompareAudio(DRIVER *const driver, const AUDIO_EVENT *const event)
{
    if (driver->expected_audio == nullptr || driver->audio_differs) {
        return;
    }
    const size_t next = driver->matched_audio;
    if (next < driver->expected_audio_count
        && M_SameAudio(&driver->expected_audio[next], event)) {
        driver->matched_audio++;
        return;
    }
    driver->audio_differs = true;
}

static void M_RecordAudio(DRIVER *const driver)
{
    const PORT *const port = driver->port;
    if (port->audio == nullptr) {
        return;
    }
    AUDIO_EVENT batch[AUDIO_QUEUE_SIZE];
    size_t count;
    do {
        count = port->audio(port->context, batch, AUDIO_QUEUE_SIZE);
        for (size_t i = 0; i < count; i++) {
            batch[i].frame = driver->frame;
            Array_Append(&driver->audio, batch[i]);
            M_CompareAudio(driver, &batch[i]);
        }
    } while (count == AUDIO_QUEUE_SIZE);
}

void Driver_EndCalc(DRIVER *const driver)
{
    driver->port->sample(driver->port->context, driver->row);
    M_RecordAudio(driver);
    State_WriteRow(driver->state, driver->frame, driver->row);
    if (driver->compare != nullptr) {
        Compare_StateRow(driver->compare, driver->frame, driver->row);
    }
    driver->rows++;
}

// Returns the first screenshot frame at or after frame, or UINT32_MAX.
static uint32_t M_NextShot(const DRIVER *const driver, const uint32_t frame)
{
    const SHOTS *const shots = &driver->run->shots;
    uint32_t next = UINT32_MAX;
    if (shots->every != 0) {
        const uint64_t multiple =
            ((uint64_t)frame + shots->every - 1) / shots->every * shots->every;
        next = multiple < UINT32_MAX ? (uint32_t)multiple : next;
    }
    for (int32_t i = 0; i < shots->frames.count; i++) {
        const uint32_t shot = shots->frames.items[i];
        if (shot >= frame && shot < next) {
            next = shot;
        }
    }
    return next;
}

// Tells whether run selects screenshots, or the frames of a lockstep run.
static bool M_HasShots(const RUN *const run)
{
    return run->shots.every != 0 || run->shots.frames.count > 0;
}

bool Driver_WantsShot(const DRIVER *const driver)
{
    const RUN *const run = driver->run;
    if (run->ring_path != nullptr && !M_HasShots(run)) {
        return true;
    }
    return M_NextShot(driver, driver->frame) == driver->frame;
}

// Returns whether frame draws.
static bool M_WantsDraw(const DRIVER *const driver, const uint32_t frame)
{
    const RUN *const run = driver->run;
    if (run->headless) {
        return false;
    }
    const bool shots = M_HasShots(run);
    if (run->ring_path != nullptr && (!run->fast || !shots)) {
        return true;
    }
    const uint32_t next = M_NextShot(driver, frame);
    if (run->fast) {
        return next != UINT32_MAX && next - frame <= driver->game->draw_frames;
    }
    return run->live || !shots || next != UINT32_MAX;
}

bool Driver_WantsDraw(const DRIVER *const driver)
{
    return M_WantsDraw(driver, driver->frame);
}

static RESULT M_WriteShot(DRIVER *const driver, const IMAGE *const screen)
{
    FAIL_IF(
        screen->width != driver->game->width
            || screen->height != driver->game->height,
        "the screen is %dx%d, not %dx%d", screen->width, screen->height,
        driver->game->width, driver->game->height);
    WRITER writer;
    MUST(Writer_OpenFile(
        &writer,
        Compare_ShotPath(
            Arena_Allocator(&driver->arena), driver->run->out_dir, "shots",
            driver->frame)));
    Image_EncodePng(screen, &writer);
    driver->shots++;
    return Writer_Close(&writer);
}

// Tells whether a is a weaker pair than b: a smaller largest difference
// of one channel, or as large over fewer pixels.
static bool M_Weaker(const SHOT_DIFF *const a, const SHOT_DIFF *const b)
{
    if (a->max_delta != b->max_delta) {
        return a->max_delta < b->max_delta;
    }
    return a->different_pixels < b->different_pixels;
}

// Returns the slot of lockstep's pairs that diff takes: a new one while
// there is room, else the weakest pair after the first when diff is
// stronger, else -1.
static int32_t M_PairSlot(
    const M_LOCKSTEP *const lockstep, const SHOT_DIFF *const diff,
    const uint32_t max_pairs)
{
    const int32_t count = lockstep->pairs.count;
    if (max_pairs == 0 || (uint32_t)count < max_pairs) {
        return count;
    }
    int32_t weakest = -1;
    for (int32_t i = 1; i < count; i++) {
        const SHOT_DIFF *const pair = &lockstep->pairs.items[i];
        if (weakest < 0 || M_Weaker(pair, &lockstep->pairs.items[weakest])) {
            weakest = i;
        }
    }
    if (weakest < 0 || !M_Weaker(&lockstep->pairs.items[weakest], diff)) {
        return -1;
    }
    return weakest;
}

static IMAGE M_CopyImage(const IMAGE *const src)
{
    IMAGE dst = Image_Create(src->width, src->height, &g_HeapAllocator);
    memcpy(
        dst.pixels, src->pixels, (size_t)src->width * (size_t)src->height * 4);
    return dst;
}

static void M_FreeKept(M_LOCKSTEP *const lockstep)
{
    for (int32_t i = 0; i < lockstep->kept.count; i++) {
        Image_Free(&lockstep->kept.items[i].run);
        Image_Free(&lockstep->kept.items[i].other);
    }
    Array_Free(&lockstep->kept);
    Array_Free(&lockstep->different);
}

static bool M_HasKeptPair(
    const M_LOCKSTEP *const lockstep, const SHOT_DIFF *const diff,
    const IMAGE *const run, const IMAGE *const other)
{
    const size_t bytes = (size_t)run->width * (size_t)run->height * 4;
    for (int32_t i = 0; i < lockstep->kept.count; i++) {
        const SHOT_DIFF *const pair = &lockstep->pairs.items[i];
        if (pair->different_pixels != diff->different_pixels
            || pair->max_delta != diff->max_delta
            || pair->total_delta != diff->total_delta) {
            continue;
        }
        const M_KEPT_PAIR *const kept = &lockstep->kept.items[i];
        if (memcmp(kept->run.pixels, run->pixels, bytes) == 0
            && memcmp(kept->other.pixels, other->pixels, bytes) == 0) {
            return true;
        }
    }
    return false;
}

// Frees the other run's frame: its slot of the ring, or the stored
// frame's pixels.
static void M_ReleaseOther(DRIVER *const driver)
{
    if (driver->ring != nullptr) {
        FrameRing_Release(driver->ring);
    } else if (driver->other.pixels != nullptr) {
        Image_Free(&driver->other);
    }
    driver->has_other = false;
}

// Compares screen with the other run's frame and keeps the pair when it
// differs, is unique among kept pairs, and is among the strongest so far.
static RESULT M_CompareRing(DRIVER *const driver, const IMAGE *const screen)
{
    const RUN *const run = driver->run;
    if (!driver->has_other) {
        uint32_t skipped_calcs = 0;
        MUST(M_ReceiveOther(driver, &skipped_calcs));
    }
    const IMAGE other = driver->other;
    driver->has_other = false;
    SHOT_DIFF diff;
    SHOT_BOX box;
    Compare_Scan(screen, &other, driver->frame, run->tolerance, &diff, &box);
    M_LOCKSTEP *const lockstep = &driver->lockstep;
    lockstep->frames++;
    RESULT result = OK;
    if (diff.different_pixels != 0) {
        SHOT_BOX *const all = &lockstep->box;
        if (lockstep->different_frames == 0) {
            lockstep->first_different_frame = driver->frame;
            *all = box;
        } else {
            all->left = box.left < all->left ? box.left : all->left;
            all->top = box.top < all->top ? box.top : all->top;
            all->right = box.right > all->right ? box.right : all->right;
            all->bottom = box.bottom > all->bottom ? box.bottom : all->bottom;
        }
        lockstep->different_frames++;
        lockstep->pixels += diff.different_pixels;
        const M_DIFFERENT_FRAME row = { .diff = diff, .box = box };
        Array_Append(&lockstep->different, row);
        if (diff.max_delta > lockstep->max_delta) {
            lockstep->max_delta = diff.max_delta;
        }
        const bool duplicate = run->max_pairs > 0
            && M_HasKeptPair(lockstep, &diff, screen, &other);
        const int32_t slot =
            duplicate ? -1 : M_PairSlot(lockstep, &diff, run->max_pairs);
        if (slot >= 0) {
            if (run->max_pairs > 0) {
                M_KEPT_PAIR pair = {
                    .run = M_CopyImage(screen),
                    .other = M_CopyImage(&other),
                };
                if (slot == lockstep->pairs.count) {
                    Array_Append(&lockstep->pairs, diff);
                    Array_Append(&lockstep->kept, pair);
                } else {
                    Image_Free(&lockstep->kept.items[slot].run);
                    Image_Free(&lockstep->kept.items[slot].other);
                    lockstep->pairs.items[slot] = diff;
                    lockstep->kept.items[slot] = pair;
                }
            } else {
                result = Compare_WritePair(
                    screen, &other, driver->frame, run->out_dir,
                    run->ring_out_dir);
                if (IS_OK(result)) {
                    Array_Append(&lockstep->pairs, diff);
                }
            }
        }
        driver->lockstep_over = run->stop_at_first;
    }
    M_ReleaseOther(driver);
    return result;
}

// Hands screen to the other lockstep run.
static RESULT M_Lockstep(DRIVER *const driver, const IMAGE *const screen)
{
    FAIL_IF(
        screen->width != driver->game->width
            || screen->height != driver->game->height,
        "the screen is %dx%d, not %dx%d", screen->width, screen->height,
        driver->game->width, driver->game->height);
    if (M_Compares(driver)) {
        return M_CompareRing(driver, screen);
    }
    const uint32_t skipped_calcs = driver->skipped_calcs;
    driver->skipped_calcs = 0;
    return FrameRing_Publish(
        driver->ring, screen, skipped_calcs, &driver->lockstep_over);
}

RESULT Driver_ReserveScreen(DRIVER *const driver, IMAGE *const out)
{
    *out = (IMAGE) {};
    if (driver->ring == nullptr || M_Compares(driver)) {
        return OK;
    }
    return FrameRing_Reserve(driver->ring, out, &driver->lockstep_over);
}

RESULT Driver_EndFrame(DRIVER *const driver, const IMAGE *const screen)
{
    if (screen != nullptr
        && (driver->run->ring_path != nullptr || M_Compares(driver))) {
        MUST(M_Lockstep(driver, screen), "frame %" PRIu32, driver->frame);
    } else if (screen != nullptr) {
        MUST(M_WriteShot(driver, screen), "frame %" PRIu32, driver->frame);
    }
    if (driver->ring != nullptr) {
        FrameRing_CountFrame(driver->ring);
    }
    if (driver->frame_calcs > 0) {
        const M_FRAME_CALCS item = {
            .frame = driver->frame,
            .calcs = driver->frame_calcs,
        };
        Array_Append(&driver->calcs, item);
        driver->frame_calcs = 0;
    }
    if (driver->run->role == RUN_CAPTURE) {
        const uint32_t pad = driver->run->live
            ? driver->live_pad
            : Script_PadButtons(&driver->script, driver->frame);
        Script_RecordPadButtons(&driver->recorded, driver->frame, pad);
        Script_RecordKey(&driver->recorded, driver->frame, Driver_Key(driver));
    }
    driver->frame++;
    const PORT *const port = driver->port;
    if (driver->run->fast && port->request_full_repaint != nullptr
        && M_WantsDraw(driver, driver->frame)
        && !M_WantsDraw(driver, driver->frame - 1)) {
        port->request_full_repaint(port->context);
    }
    if (driver->frame % M_PROGRESS_FRAMES == 0) {
        printf("frame %" PRIu32 "\n", driver->frame);
        fflush(stdout);
    }
    return OK;
}

bool Driver_Done(const DRIVER *const driver)
{
    if (driver->lockstep_over) {
        return true;
    }
    if (driver->run->role == RUN_REPLAY) {
        return driver->frame >= driver->manifest.frames;
    }
    if (driver->run->live) {
        return false;
    }
    if (driver->script.frames != 0) {
        return driver->frame >= driver->script.frames;
    }
    const SCRIPT *const script = &driver->script;
    uint32_t last_input = script->inputs.count == 0
        ? 0
        : script->inputs.items[script->inputs.count - 1].frame;
    if (script->pads.count > 0) {
        const uint32_t last_pad =
            script->pads.items[script->pads.count - 1].frame;
        if (last_pad > last_input) {
            last_input = last_pad;
        }
    }
    if (script->keys.count > 0) {
        const uint32_t last_key =
            script->keys.items[script->keys.count - 1].frame;
        if (last_key > last_input) {
            last_input = last_key;
        }
    }
    if (script->dates.count > 0) {
        const uint32_t last_date =
            script->dates.items[script->dates.count - 1].frame;
        if (last_date > last_input) {
            last_input = last_date;
        }
    }
    if (script->clocks.count > 0) {
        const uint32_t last_clock =
            script->clocks.items[script->clocks.count - 1].frame;
        if (last_clock > last_input) {
            last_input = last_clock;
        }
    }
    return driver->frame > last_input
        && driver->port->idle(driver->port->context);
}

static RESULT M_WriteFile(
    DRIVER *const driver, const char *const name,
    void (*write)(DRIVER *driver, WRITER *out))
{
    char *const path = M_Join(&driver->arena, driver->run->out_dir, name);
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    write(driver, &writer);
    return Writer_Close(&writer);
}

// Returns the bytes that write writes, from the driver's arena.
static ZIP_ENTRY M_Entry(
    DRIVER *const driver, const char *const name,
    void (*write)(DRIVER *driver, WRITER *out))
{
    WRITER writer;
    Writer_OpenBuffer(&writer, Arena_Allocator(&driver->arena), name);
    write(driver, &writer);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    return (ZIP_ENTRY) { .name = name, .data = data, .size = size };
}

static void M_WriteManifest(DRIVER *const driver, WRITER *const out)
{
    const RUN *const run = driver->run;
    CASE_MANIFEST manifest = {
        .format = CASE_FORMAT,
        .game = driver->game->id,
        .game_version = driver->game->version,
        .backend = driver->backend,
        .backend_options = driver->backend_options,
        .columns_version = driver->game->columns_version,
        .frames = driver->frame,
        .rows = driver->rows,
        .choices = driver->row + driver->game->column_count,
        .note = run->note,
        .steps = driver->steps.items,
        .step_count = (size_t)driver->steps.count,
        .starts = driver->script.starts.items,
        .start_count = (size_t)driver->script.starts.count,
    };
    Case_WriteManifest(out, driver->game, &manifest);
}

static void M_WriteInputs(DRIVER *const driver, WRITER *const out)
{
    Script_Write(out, driver->game, &driver->recorded);
}

static void M_WriteAudio(DRIVER *const driver, WRITER *const out)
{
    AudioEvents_Write(out, driver->audio.items, (size_t)driver->audio.count);
}

// Formats event as its line of audio.txt, or "none" for nullptr.
static void M_FormatAudio(
    const AUDIO_EVENT *const event, char out[AUDIO_EVENT_LINE_SIZE])
{
    if (event == nullptr) {
        snprintf(out, AUDIO_EVENT_LINE_SIZE, "none");
        return;
    }
    AudioEvents_Format(event, out, AUDIO_EVENT_LINE_SIZE);
}

// Adds the first audio event that differs to ini, as the case's and the
// run's lines of audio.txt.
static void M_SetAudioDifference(INI *const ini, const DRIVER *const driver)
{
    const size_t next = driver->matched_audio;
    const AUDIO_EVENT *const expected = next < driver->expected_audio_count
        ? &driver->expected_audio[next]
        : nullptr;
    const AUDIO_EVENT *const actual = next < (size_t)driver->audio.count
        ? &driver->audio.items[next]
        : nullptr;
    char expected_line[AUDIO_EVENT_LINE_SIZE];
    char actual_line[AUDIO_EVENT_LINE_SIZE];
    M_FormatAudio(expected, expected_line);
    M_FormatAudio(actual, actual_line);
    char text[2 * AUDIO_EVENT_LINE_SIZE + 32];
    snprintf(
        text, sizeof(text), "expected %s, actual %s", expected_line,
        actual_line);
    Ini_Set(ini, "report", "audio_first_diff", text);
}

static void M_FormatValue(
    char *const out, const size_t size, const COLUMN_KIND kind,
    const uint32_t value)
{
    switch (kind) {
    case COLUMN_I32:
        snprintf(out, size, "%" PRId32, (int32_t)value);
        return;
    case COLUMN_F32: {
        float number;
        memcpy(&number, &value, sizeof(number));
        snprintf(out, size, "%.9g (%08" PRIx32 ")", (double)number, value);
        return;
    }
    case COLUMN_HASH:
        snprintf(out, size, "%08" PRIx32, value);
        return;
    case COLUMN_U32:
        break;
    }
    snprintf(out, size, "%" PRIu32, value);
}

static void M_SetU64(
    INI *const ini, const char *const section, const char *const key,
    const uint64_t value)
{
    char text[32];
    snprintf(text, sizeof(text), "%" PRIu64, value);
    Ini_Set(ini, section, key, text);
}

static void M_SetValue(
    INI *const ini, const char *const section, const char *const key,
    const COLUMN_KIND kind, const uint32_t expected, const uint32_t actual)
{
    char a[40];
    char b[40];
    char text[96];
    M_FormatValue(a, sizeof(a), kind, expected);
    M_FormatValue(b, sizeof(b), kind, actual);
    snprintf(text, sizeof(text), "expected %s, actual %s", a, b);
    Ini_Set(ini, section, key, text);
}

// Adds the first row that differs to ini: its frame, each column but the
// HASH ones that differs, the running hash's low bits when they differ,
// and from the next check each HASH column that differs, or the side that
// lacks the row.
static void M_SetDifference(INI *const ini, const DRIVER *const driver)
{
    const HARNESS_GAME *const game = driver->game;
    const STATE_DIFF *const diff = &driver->diff;
    const uint32_t *const expected = diff->expected.values;
    const uint32_t *const actual = diff->actual.values;
    M_SetU64(ini, "difference", "row", diff->first_row);
    if (expected == nullptr || actual == nullptr) {
        M_SetU64(
            ini, "difference", "frame",
            (expected != nullptr ? expected : actual)[0]);
        Ini_Set(
            ini, "difference", "missing",
            expected == nullptr ? "expected" : "actual");
        return;
    }
    if (expected[0] != actual[0]) {
        M_SetValue(
            ini, "difference", "frame", COLUMN_U32, expected[0], actual[0]);
    } else {
        M_SetU64(ini, "difference", "frame", expected[0]);
    }
    for (size_t i = 0; i < game->column_count; i++) {
        if (game->columns[i].kind != COLUMN_HASH
            && expected[i + 1] != actual[i + 1]) {
            M_SetValue(
                ini, "difference", game->columns[i].name, game->columns[i].kind,
                expected[i + 1], actual[i + 1]);
        }
    }
    if (diff->expected.hash != diff->actual.hash) {
        M_SetValue(
            ini, "difference", "running_hash", COLUMN_U32, diff->expected.hash,
            diff->actual.hash);
    }
    if (diff->check_expected == nullptr) {
        return;
    }
    M_SetU64(ini, "check", "row", diff->check_row);
    for (size_t i = 0; i < game->column_count; i++) {
        const uint32_t a = diff->check_expected[i + 1];
        const uint32_t b = diff->check_actual[i + 1];
        if (game->columns[i].kind == COLUMN_HASH && a != b) {
            M_SetValue(ini, "check", game->columns[i].name, COLUMN_HASH, a, b);
        }
    }
}

// Counts the choices of the run's last row that differ from the case's.
static uint32_t M_CountChoices(const DRIVER *const driver)
{
    const HARNESS_GAME *const game = driver->game;
    const uint32_t *const actual = driver->row + game->column_count;
    uint32_t count = 0;
    for (size_t i = 0; i < game->choice_count; i++) {
        count += driver->manifest.choices[i] != actual[i];
    }
    return count;
}

// Adds each choice of the run that differs from the case's to ini.
static void M_SetChoices(INI *const ini, const DRIVER *const driver)
{
    const HARNESS_GAME *const game = driver->game;
    const uint32_t *const actual = driver->row + game->column_count;
    for (size_t i = 0; i < game->choice_count; i++) {
        const uint32_t expected = driver->manifest.choices[i];
        if (expected != actual[i]) {
            M_SetValue(
                ini, "choices", game->choices[i].name, game->choices[i].kind,
                expected, actual[i]);
        }
    }
}

// Adds what a comparing lockstep run found to ini.
static void M_SetLockstep(INI *const ini, const DRIVER *const driver)
{
    const M_LOCKSTEP *const lockstep = &driver->lockstep;
    M_SetU64(ini, "lockstep", "tolerance", driver->run->tolerance);
    M_SetU64(ini, "lockstep", "frames", lockstep->frames);
    if (M_HasShots(driver->run) && driver->run->shots.spec != nullptr) {
        Ini_Set(ini, "lockstep", "sample", driver->run->shots.spec);
    }
    M_SetU64(ini, "lockstep", "different_frames", lockstep->different_frames);
    if (lockstep->different_frames == 0) {
        return;
    }
    M_SetU64(
        ini, "lockstep", "first_different_frame",
        lockstep->first_different_frame);
    M_SetU64(ini, "lockstep", "written_pairs", (uint64_t)lockstep->pairs.count);
    M_SetU64(ini, "lockstep", "max_delta", lockstep->max_delta);
    M_SetU64(ini, "lockstep", "different_pixels", (uint64_t)lockstep->pixels);
    const SHOT_BOX *const box = &lockstep->box;
    char text[64];
    snprintf(
        text, sizeof(text), "%d,%d,%d,%d", box->left, box->top, box->right,
        box->bottom);
    Ini_Set(ini, "lockstep", "box", text);
}

static int M_CompareFrames(const void *const a, const void *const b)
{
    const uint32_t frame_a = ((const SHOT_DIFF *)a)->frame;
    const uint32_t frame_b = ((const SHOT_DIFF *)b)->frame;
    return (frame_a > frame_b) - (frame_a < frame_b);
}

// Writes shots.tsv of a comparing lockstep run: the pairs that differ and
// that it wrote, in frame order, as Compare_Shots writes them.
static void M_WriteLockstepPairs(DRIVER *const driver, WRITER *const out)
{
    qsort(
        driver->lockstep.pairs.items, (size_t)driver->lockstep.pairs.count,
        sizeof(SHOT_DIFF), M_CompareFrames);
    const char *const head =
        "frame\tdifferent_pixels\tmax_delta\ttotal_delta\n";
    Writer_WriteBytes(out, head, strlen(head));
    for (int32_t i = 0; i < driver->lockstep.pairs.count; i++) {
        const SHOT_DIFF *const diff = &driver->lockstep.pairs.items[i];
        char line[96];
        const int length = snprintf(
            line, sizeof(line), "%" PRIu32 "\t%lld\t%u\t%lld\n", diff->frame,
            (long long)diff->different_pixels, diff->max_delta,
            (long long)diff->total_delta);
        Writer_WriteBytes(out, line, (size_t)length);
    }
}

// Writes frames.tsv of a comparing lockstep run: every frame that
// differs, in frame order, with the bounds of its differing pixels.
static void M_WriteLockstepFrames(DRIVER *const driver, WRITER *const out)
{
    const char *const head =
        "frame\tdifferent_pixels\tmax_delta\t"
        "total_delta\tleft\ttop\tright\tbottom\n";
    Writer_WriteBytes(out, head, strlen(head));
    for (int32_t i = 0; i < driver->lockstep.different.count; i++) {
        const M_DIFFERENT_FRAME *const row =
            &driver->lockstep.different.items[i];
        char line[160];
        const int length = snprintf(
            line, sizeof(line), "%" PRIu32 "\t%lld\t%u\t%lld\t%d\t%d\t%d\t%d\n",
            row->diff.frame, (long long)row->diff.different_pixels,
            row->diff.max_delta, (long long)row->diff.total_delta,
            row->box.left, row->box.top, row->box.right, row->box.bottom);
        Writer_WriteBytes(out, line, (size_t)length);
    }
}

static void M_WriteReport(DRIVER *const driver, WRITER *const out)
{
    INI *ini;
    if (!Result_Log(
            Ini_Parse("", 0, &g_HeapAllocator, &ini), LOG_LEVEL_ERROR)) {
        return;
    }
    const STATE_DIFF *const diff = &driver->diff;
    M_SetU64(ini, "report", "frames", driver->frame);
    M_SetU64(ini, "report", "rows", driver->rows);
    M_SetU64(ini, "report", "shots", driver->shots);
    if (driver->run->against_dir != nullptr) {
        M_SetU64(ini, "report", "different_shots", driver->different_shots);
    }
    M_SetChoices(ini, driver);
    M_SetU64(ini, "report", "different_choices", driver->different_choices);
    if (driver->port->audio != nullptr) {
        M_SetU64(ini, "report", "audio_events", (uint64_t)driver->audio.count);
    }
    if (driver->audio_differs) {
        M_SetAudioDifference(ini, driver);
    }
    if (driver->has_pair_stats) {
        const GFX_PAIR_STATS *const stats = &driver->pair_stats;
        M_SetU64(
            ini, "report", "unpaired_views", (uint64_t)stats->unpaired_views);
        char step[32];
        snprintf(
            step, sizeof(step), "%.9g", (double)stats->largest_camera_step);
        Ini_Set(ini, "report", "largest_camera_step", step);
        M_SetU64(
            ini, "report", "paired_worlds", (uint64_t)stats->paired_worlds);
        M_SetU64(
            ini, "report", "zero_scale_worlds",
            (uint64_t)stats->zero_scale_worlds);
        M_SetU64(
            ini, "report", "sheared_worlds", (uint64_t)stats->sheared_worlds);
        M_SetU64(
            ini, "report", "flipped_worlds", (uint64_t)stats->flipped_worlds);
    }
    if (M_Compares(driver)) {
        M_SetLockstep(ini, driver);
    }
    if (diff->differs) {
        M_SetDifference(ini, driver);
    }
    Ini_Write(ini, out);
    Ini_Free(ini);
}

static RESULT M_WriteCase(DRIVER *const driver, const ZIP_ENTRY *const state)
{
    ARRAY(ZIP_ENTRY) entries;
    Array_Create(&entries, Arena_Allocator(&driver->arena));
    Array_Append(&entries, M_Entry(driver, "case.ini", M_WriteManifest));
    Array_Append(&entries, M_Entry(driver, "inputs.txt", M_WriteInputs));
    if (driver->port->audio != nullptr) {
        Array_Append(&entries, M_Entry(driver, "audio.txt", M_WriteAudio));
    }
    Array_Append(&entries, *state);
    Array_AppendSlice(&entries, driver->entries.items, driver->entries.count);
    WRITER writer;
    MUST(Writer_OpenFile(&writer, driver->run->case_path));
    const int level = driver->run->zip_level;
    const RESULT result = Zip_Write(
        &writer, entries.items, (size_t)entries.count,
        level != 0 ? level : ZIP_LEVEL_BEST);
    const RESULT closed = Writer_Close(&writer);
    MUST(result);
    return closed;
}

// Writes calcs_path of a replay that is not native: the calcs that it
// skipped, by frame.
static void M_WriteCalcs(DRIVER *const driver, WRITER *const out)
{
    const char *const head = "# frame calcs\n";
    Writer_WriteBytes(out, head, strlen(head));
    for (int32_t i = 0; i < driver->calcs.count; i++) {
        const M_FRAME_CALCS *const item = &driver->calcs.items[i];
        char line[32];
        const int length = snprintf(
            line, sizeof(line), "%" PRIu32 " %" PRIu32 "\n", item->frame,
            item->calcs);
        Writer_WriteBytes(out, line, (size_t)length);
    }
}

// Writes the outputs of a run: a capture's case, or a replay's rows and
// report, which a replay cut short also keeps, without the screenshots'
// comparison.
static RESULT M_Finish(
    DRIVER *const driver, const ZIP_ENTRY *const state, const bool completed)
{
    const RUN *const run = driver->run;
    if (run->role == RUN_CAPTURE) {
        return M_WriteCase(driver, state);
    }
    char *const path = M_Join(&driver->arena, run->out_dir, "state.bin");
    WRITER writer;
    MUST(Writer_OpenFile(&writer, path));
    Writer_WriteBytes(&writer, state->data, state->size);
    MUST(Writer_Close(&writer));
    if (driver->port->audio != nullptr) {
        MUST(M_WriteFile(driver, "audio.txt", M_WriteAudio));
    }
    if (run->calcs_path != nullptr && !M_IsNative(driver)) {
        WRITER calcs;
        MUST(Writer_OpenFile(&calcs, run->calcs_path));
        M_WriteCalcs(driver, &calcs);
        MUST(Writer_Close(&calcs));
    }
    if (completed && run->against_dir != nullptr) {
        MUST(Compare_Shots(
            run->out_dir, run->against_dir, run->out_dir,
            &driver->different_shots));
    }
    if (M_Compares(driver)) {
        for (int32_t i = 0; i < driver->lockstep.kept.count; i++) {
            MUST(Compare_WritePair(
                &driver->lockstep.kept.items[i].run,
                &driver->lockstep.kept.items[i].other,
                driver->lockstep.pairs.items[i].frame, run->out_dir,
                run->ring_out_dir));
        }
        MUST(M_WriteFile(driver, "shots.tsv", M_WriteLockstepPairs));
        MUST(M_WriteFile(driver, "frames.tsv", M_WriteLockstepFrames));
    }
    return M_WriteFile(driver, "report.ini", M_WriteReport);
}

const char *Driver_DrawDumpPath(DRIVER *const driver)
{
    const RUN *const run = driver->run;
    if (!run->dump_draws || driver->frame != run->dump_frame) {
        return nullptr;
    }
    return M_Join(&driver->arena, run->out_dir, "draws.txt");
}

void Driver_SetPairStats(DRIVER *const driver, const GFX_PAIR_STATS stats)
{
    driver->has_pair_stats = true;
    driver->pair_stats = stats;
}

// Takes an expected audio event that the run did not reach as missing. A
// replay cut short misses only those of the frames that it ran.
static void M_CheckAudioReached(DRIVER *const driver, const bool completed)
{
    const size_t next = driver->matched_audio;
    if (driver->expected_audio == nullptr || driver->audio_differs
        || next >= driver->expected_audio_count) {
        return;
    }
    if (completed || driver->expected_audio[next].frame < driver->frame) {
        driver->audio_differs = true;
    }
}

RESULT Driver_Close(
    DRIVER *const driver, const bool completed, bool *const differs)
{
    RESULT result = OK;
    if (driver->has_other && driver->ring == nullptr) {
        M_ReleaseOther(driver);
    }
    if (driver->ring != nullptr) {
        // Lets the other run go on, or stop, before this one writes its
        // outputs.
        FrameRing_Close(driver->ring, completed);
        driver->ring = nullptr;
    }
    M_CheckAudioReached(driver, completed);
    if (driver->compare != nullptr) {
        Compare_CloseState(driver->compare, &driver->diff);
        driver->different_choices = M_CountChoices(driver);
        result = State_CloseReader(driver->expected);
        Reader_Close(&driver->state_in);
    }
    if (driver->state != nullptr) {
        const RESULT closed = State_CloseWriter(driver->state);
        size_t size;
        uint8_t *const bytes = Writer_TakeBuffer(&driver->state_out, &size);
        const ZIP_ENTRY state = { "state.bin", bytes, size };
        if (IS_OK(result)) {
            result = closed;
        } else {
            Result_Ignore(closed);
        }
        const bool replay = driver->run->role == RUN_REPLAY;
        if (IS_OK(result) && (completed || replay)) {
            result = M_Finish(driver, &state, completed);
        }
        Allocator_Free(&g_HeapAllocator, bytes, size);
        Result_Ignore(Writer_Close(&driver->state_out));
    }
    *differs = driver->diff.differs || driver->different_shots != 0
        || driver->different_choices != 0
        || driver->lockstep.different_frames != 0 || driver->audio_differs;
    M_FreeKept(&driver->lockstep);
    Script_Free(&driver->script);
    Script_Free(&driver->recorded);
    Arena_Free(&driver->arena);
    Mem_Free(driver);
    return result;
}
