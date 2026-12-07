#include "replay/bot/recorder.h"

#include "replay/th04/harness.h"
#include "th04/program.h"
#include "th04/scene.h"
#include "th04/settings.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/vfs/normalize.h"
#include "shell/game/data.h"
#include "shell/game/files.h"
#include "shell/game/fonts.h"
#include "shell/null/files.h"

#include <SDL3/SDL_stdinc.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Records actual boot, menu selection and play. Start choices are keyboard
// scripts, never modifications of resident or actor state. User writes live
// only in the same private memory overlay used by the TH02 recorder.

#define M_USER_FILES 8
#define M_PREFIX_LIMIT 5000
#define M_END_LIMIT 20000

typedef struct {
    VFS_SOURCE base;
    struct {
        char *path;
        void *data;
        size_t size;
    } files[M_USER_FILES];
    size_t count;
} M_USER_SOURCE;

typedef enum { M_UP, M_DOWN, M_RIGHT, M_OK, M_CANCEL } M_KEY;

static const char *m_DataPath;
static int32_t m_Rank = 1;
static CHARACTER m_Character = CHARACTER_REIMU;
static SHOT_TYPE m_Shot = SHOT_A;
static bool m_Extra;
static bool m_Initialized;
static bool m_InGameplay;
static bool m_Failed;
static int32_t m_Frame;
static int32_t m_Setbacks;
static uint8_t m_Misses;
static int32_t m_MenuFrame;
static int32_t m_SelectionFrame;
static M_KEY m_MenuKeys[16];
static size_t m_MenuCount;
static PROGRAM_VIEW m_View;

static size_t M_FindUserFile(
    const VFS_SOURCE *const base, const char *const path)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        if (SDL_strcasecmp(source->files[i].path, path) == 0) {
            return i;
        }
    }
    return SIZE_MAX;
}

static bool M_UserContains(
    const VFS_SOURCE *const source, const char *const path)
{
    return M_FindUserFile(source, path) != SIZE_MAX;
}

static RESULT M_UserOpen(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    const size_t i = M_FindUserFile(base, path);
    FAIL_IF(i == SIZE_MAX, "%s: not written", path);
    Reader_OpenBuffer(out, source->files[i].data, source->files[i].size, path);
    return OK;
}

static void M_UserList(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_USER_SOURCE *const source = (const M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        const char *const name =
            VfsNormalize_NameBelow(source->files[i].path, dir);
        if (name != nullptr) {
            visit(user, name);
        }
    }
}

static RESULT M_UserWrite(
    VFS_SOURCE *const base, const char *const path, const void *const data,
    const size_t size)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    size_t i = M_FindUserFile(base, path);
    if (i == SIZE_MAX) {
        FAIL_IF(source->count == M_USER_FILES, "%s: too many files", path);
        i = source->count++;
        source->files[i].path = Mem_Dup(path, strlen(path) + 1);
    } else {
        Mem_Free(source->files[i].data);
    }
    source->files[i].data = Mem_Dup(data, size);
    source->files[i].size = size;
    return OK;
}

static RESULT M_UserRemove(VFS_SOURCE *const base, const char *const path)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    const size_t i = M_FindUserFile(base, path);
    if (i != SIZE_MAX) {
        Mem_Free(source->files[i].path);
        Mem_Free(source->files[i].data);
        source->files[i] = source->files[--source->count];
    }
    return OK;
}

static void M_UserClose(VFS_SOURCE *const base)
{
    M_USER_SOURCE *const source = (M_USER_SOURCE *)base;
    for (size_t i = 0; i < source->count; i++) {
        Mem_Free(source->files[i].path);
        Mem_Free(source->files[i].data);
    }
    Mem_Free(source);
}

static const VFS_SOURCE_FUNCS m_UserFuncs = {
    .contains = M_UserContains,
    .open = M_UserOpen,
    .list = M_UserList,
    .write = M_UserWrite,
    .close = M_UserClose,
    .remove = M_UserRemove,
};

static void M_MountUserFiles(void)
{
    M_USER_SOURCE *const source = Mem_AllocZ(sizeof(*source));
    source->base.funcs = &m_UserFuncs;
    source->base.name = "memory";
    Vfs_MountSource(Shell_GetUserFiles(), "", &source->base, 0);
}

static RESULT M_SetStart(const char *const name, const char *const value)
{
    if (strcmp(name, "difficulty") == 0) {
        static const char *const ranks[] = {
            "easy", "normal", "hard", "lunatic", "extra",
        };
        for (size_t i = 0; i < ARRAY_SIZE(ranks); i++) {
            if (strcmp(value, ranks[i]) == 0) {
                m_Extra = i == 4;
                m_Rank = m_Extra ? 1 : (int32_t)i;
                return OK;
            }
        }
    } else if (strcmp(name, "character") == 0) {
        if (strcmp(value, "reimu") == 0 || strcmp(value, "marisa") == 0) {
            m_Character = strcmp(value, "reimu") == 0 //
                ? CHARACTER_REIMU
                : CHARACTER_MARISA;
            return OK;
        }
    } else if (strcmp(name, "shot") == 0) {
        if (strcmp(value, "a") == 0 || strcmp(value, "b") == 0) {
            m_Shot = strcmp(value, "a") == 0 ? SHOT_A : SHOT_B;
            return OK;
        }
    }
    return FAIL("unsupported TH04 start %s=%s", name, value);
}

static RESULT M_Start(void)
{
    // The shared recorder opens the image without a game marker. Mount it
    // exactly as the native backend does, below the TH04 archive directory.
    MUST(NullShell_OpenFiles(nullptr, nullptr));
    MUST(Shell_MountData(
        Shell_GetFiles(), m_DataPath, g_GameDesc.data_files[0]));
    MUST(Shell_MountBuiltinFiles(Shell_GetFiles()));
    MUST(Shell_ResetFonts(false));
    M_MountUserFiles();
    Config_SetDefaults(&g_SettingsSchema, &g_Settings);
    m_InGameplay = false;
    m_Failed = false;
    m_Frame = 0;
    m_Setbacks = 0;
    m_Misses = 0;
    m_MenuFrame = -1;
    m_SelectionFrame = -1;
    m_MenuCount = 0;
    memset(&m_View, 0, sizeof(m_View));
    m_Initialized = true;
    return g_GameDesc.init();
}

static void M_Key(INPUT_SAMPLE *const sample, const M_KEY key)
{
    switch (key) {
    case M_UP:
        sample->up = true;
        break;
    case M_DOWN:
        sample->down = true;
        break;
    case M_RIGHT:
        sample->right = true;
        break;
    case M_OK:
        sample->ok = true;
        break;
    case M_CANCEL:
        sample->cancel = true;
        break;
    }
}

static void M_MenuScript(void)
{
    const int32_t rank = m_View.session.options.rank;
    if (!m_Extra && rank != m_Rank) {
        // Up twice reaches Options without crossing the possibly locked
        // Extra row. Options initially selects Rank.
        m_MenuKeys[m_MenuCount++] = M_UP;
        m_MenuKeys[m_MenuCount++] = M_UP;
        m_MenuKeys[m_MenuCount++] = M_OK;
        const int32_t changes = (m_Rank + 4 - rank) % 4;
        for (int32_t i = 0; i < changes; i++) {
            m_MenuKeys[m_MenuCount++] = M_RIGHT;
        }
        m_MenuKeys[m_MenuCount++] = M_CANCEL;
        m_MenuKeys[m_MenuCount++] = M_DOWN;
        m_MenuKeys[m_MenuCount++] = M_DOWN;
    }
    if (m_Extra) {
        m_MenuKeys[m_MenuCount++] = M_DOWN;
    }
    m_MenuKeys[m_MenuCount++] = M_OK;
}

// Returns the top scene, SCENE_NONE when none is open.
static SCENE M_Top(void)
{
    const int32_t depth = g_SceneStack->depth;
    return depth == 0 ? SCENE_NONE : g_SceneStack->scenes[depth - 1];
}

static bool M_ScriptInput(const int32_t frame, void *const input)
{
    if (m_InGameplay) {
        return false;
    }
    INPUT_SAMPLE *const sample = input;
    memset(sample, 0, sizeof(*sample));
    sample->focus = true;
    if (M_Top() == SCENE_SELECTION) {
        if (m_SelectionFrame < 0) {
            m_SelectionFrame = frame;
        }
        const int32_t at = frame - m_SelectionFrame;
        if (at >= 96 && at < 100 && m_Character == CHARACTER_MARISA) {
            sample->right = true;
        } else if ((at >= 160 && at < 164) || (at >= 320 && at < 324)) {
            sample->ok = true;
        } else if (at >= 256 && at < 260 && m_Shot == SHOT_B) {
            sample->down = true;
        }
        return true;
    }
    if (m_View.session.program == PROGRAM_OPENING && m_View.session.seed > 0) {
        if (m_MenuFrame < 0) {
            m_MenuFrame = frame + 60;
            M_MenuScript();
        }
        const int32_t at = frame - m_MenuFrame;
        if (at >= 0 && at / 48 < (int32_t)m_MenuCount && at % 48 < 4) {
            M_Key(sample, m_MenuKeys[at / 48]);
        }
    } else if (frame % 60 < 4) {
        // Accept setup and skip logo/title only through their normal keys.
        sample->shot = true;
        sample->ok = true;
    }
    return true;
}

static bool M_Tick(const void *const input)
{
    INPUT_SAMPLE sample = *(const INPUT_SAMPLE *)input;
    sample.frame_microseconds = ((uint64_t)m_Frame * 1000 + 59) / 60 * 1000;
    sample.origin_microseconds = 0;
    sample.scanout_microseconds = sample.frame_microseconds;
    m_Frame++;
    const bool running = g_GameDesc.tick(&sample);
    Program_GetView(&m_View);
    if (!m_InGameplay && m_View.gameplay.actors_active
        && m_View.gameplay.frame > 0 && m_View.session.demo == 0) {
        m_InGameplay = true;
        m_Failed = m_View.session.character != m_Character
            || m_View.session.shot != m_Shot
            || m_View.session.stage != (m_Extra ? STAGE_EXTRA : STAGE_ONE)
            || (!m_Extra && m_View.session.options.rank != m_Rank);
    }
    if (m_InGameplay && m_View.session.program == PROGRAM_MAIN) {
        m_Setbacks += (uint8_t)(m_View.session.misses - m_Misses);
        m_Misses = m_View.session.misses;
    }
    if ((!m_InGameplay && m_Frame >= M_PREFIX_LIMIT) || m_Failed) {
        fputs(
            "TH04 recorder: menu prefix did not admit requested loadout "
            "(Extra requires an existing legitimate unlock)\n",
            stderr);
        m_Failed = true;
        return false;
    }
    return running;
}

static int32_t M_Setbacks(void)
{
    return m_Setbacks;
}

static RECORDER_SCORE M_Score(void)
{
    RECORDER_SCORE score = { .count = 3 };
    if (!m_InGameplay) {
        return score;
    }
    score.values[0] = m_View.session.stage;
    const uint8_t *const digits = m_View.gameplay.active
        ? m_View.gameplay.score.digits
        : m_View.session.score;
    for (int i = 7; i >= 1; i--) {
        score.values[1] = score.values[1] * 10 + digits[i];
    }
    score.values[2] = m_View.gameplay.std_frames;
    return score;
}

static bool M_HasEnded(void)
{
    return m_InGameplay
        && (m_View.session.program != PROGRAM_MAIN
            || M_Top() == SCENE_GAME_OVER);
}

static uint32_t M_Buttons(const uint8_t *const input)
{
    uint32_t buttons = 0;
    for (size_t i = 0; i < g_Th04Harness.binding_count; i++) {
        const BINDING *const binding = &g_Th04Harness.bindings[i];
        for (size_t j = 0; j < g_InputSchema.count; j++) {
            const INPUT_ACTION *const action = &g_InputSchema.actions[j];
            if (strcmp(action->name, binding->name) == 0
                && *(const bool *)(input + action->offset)) {
                buttons |= binding->mask;
            }
        }
    }
    return buttons;
}

static void M_WriteButtons(FILE *const file, const uint32_t buttons)
{
    if (buttons == 0) {
        fputs("none", file);
        return;
    }
    bool first = true;
    for (size_t i = 0; i < g_Th04Harness.binding_count; i++) {
        const BINDING *const binding = &g_Th04Harness.bindings[i];
        if ((buttons & binding->mask) != 0) {
            fprintf(file, "%s%s", first ? "" : "+", binding->name);
            first = false;
        }
    }
}

// Ends only through real screen updates. A refused Game Over reaches
// registration; actual ending/name-entry pulses continue until a fresh OP
// menu advances its seed. A capped search prefix is saved as a prefix.
static RESULT M_Save(
    const char *const path, const void *const inputs, const int32_t frames)
{
    FAIL_IF(!m_InGameplay || m_Failed, "TH04 menu prefix failed");
    INPUT_SAMPLE *const suffix = Mem_AllocZ(M_END_LIMIT * sizeof(*suffix));
    int32_t count = 0;
    if (M_HasEnded()) {
        uint32_t seed = m_View.session.seed;
        unsigned stable = 0;
        while (count < M_END_LIMIT && stable < 30) {
            INPUT_SAMPLE sample = { .focus = true };
            if (stable == 0 && count % 48 < 4) {
                if (M_Top() == SCENE_GAME_OVER) {
                    sample.cancel = true;
                } else {
                    sample.shot = true;
                    sample.ok = true;
                }
            }
            suffix[count++] = sample;
            if (!M_Tick(&sample)) {
                Mem_Free(suffix);
                return FAIL("TH04 ending continuation quit before fresh OP");
            }
            if (m_View.session.program == PROGRAM_OPENING
                && M_Top() == SCENE_OPENING && m_View.session.seed != seed) {
                stable++;
            } else if (
                m_View.session.program != PROGRAM_OPENING
                || M_Top() != SCENE_OPENING) {
                stable = 0;
            }
            seed = m_View.session.seed;
        }
        if (stable < 30) {
            Mem_Free(suffix);
            return FAIL(
                "TH04 ending continuation exceeded %d frames", M_END_LIMIT);
        }
    }
    FILE *file;
    const RESULT opened = File_CreateText(path, &file);
    if (!IS_OK(opened)) {
        Mem_Free(suffix);
        return opened;
    }
    fputs("backend clock pinned\n", file);
    fprintf(file, "frames %" PRId32 "\n", frames + count);
    fputs(
        count > 0 //
            ? "# Actual ending and fresh OP included.\n"
            : "# Search prefix; campaign completion not claimed.\n",
        file);
    uint32_t held = 0;
    for (int32_t i = 0; i < frames + count; i++) {
        const uint8_t *const input = i < frames
            ? (const uint8_t *)inputs + (size_t)i * g_InputSchema.size
            : (const uint8_t *)&suffix[i - frames];
        const uint32_t buttons = M_Buttons(input);
        if (buttons != held) {
            fprintf(file, "input %" PRId32 " ", i);
            M_WriteButtons(file, buttons);
            fputc('\n', file);
            held = buttons;
        }
    }
    Mem_Free(suffix);
    const bool failed = ferror(file) != 0;
    FAIL_IF(fclose(file) != 0 || failed, "cannot write %s", path);
    return OK;
}

static void M_Stop(void)
{
    if (m_Initialized) {
        g_GameDesc.shutdown();
        m_Initialized = false;
    }
}

int main(int argc, char **argv)
{
    // Recorder_Main owns validation; retain its data argument for the
    // game-specific marker mount on every fresh candidate restart.
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
            m_DataPath = argv[++i];
        } else if (strncmp(argv[i], "--data=", 7) == 0) {
            m_DataPath = argv[i] + 7;
        }
    }
    const RECORDER_GAME game = {
        .program = "th04record",
        .input_schema = &g_InputSchema,
        .bot_ini = "replay/th04/bot.ini",
        .max_frames = 400000,
        .set_start = M_SetStart,
        .start = M_Start,
        .script_input = M_ScriptInput,
        .tick = M_Tick,
        .setbacks = M_Setbacks,
        .score = M_Score,
        .has_ended = M_HasEnded,
        .save = M_Save,
        .stop = M_Stop,
    };
    return Recorder_Main(&game, argc, argv);
}
