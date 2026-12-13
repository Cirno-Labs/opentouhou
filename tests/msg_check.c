#include "tests/msg_check.h"

#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"

typedef struct {
    VFS *files;
    const MSG_LIMITS *limits;
    int32_t count;
} M_VISIT;

void MsgCheck_Reread(
    const MSG_FILE *const file, const MSG_LIMITS *const limits,
    MSG_FILE *const out)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "msg");
    Msg_Write(file, limits, &writer);
    CHECK(Result_Log(Writer_Result(&writer), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Log(Msg_Load(&reader, limits, out), LOG_LEVEL_ERROR));
    Mem_Free(bytes);
}

void MsgCheck_Same(const MSG_FILE *const a, const MSG_FILE *const b)
{
    CHECK_EQ_INT(b->count, a->count);
    for (int32_t i = 0; i < a->count && i < b->count; i++) {
        const MSG_SCRIPT *const x = &a->scripts[i];
        const MSG_SCRIPT *const y = &b->scripts[i];
        CHECK_EQ_INT(y->count, x->count);
        for (int32_t j = 0; j < x->count && j < y->count; j++) {
            const MSG_INSTR *const p = &x->instrs[j];
            const MSG_INSTR *const q = &y->instrs[j];
            CHECK_EQ_INT(q->time, p->time);
            CHECK_EQ_INT(q->opcode, p->opcode);
            CHECK_EQ_INT(q->who, p->who);
            CHECK_EQ_INT(q->index, p->index);
            CHECK_EQ_INT(q->value, p->value);
            for (int32_t k = 0; k < MSG_PORTRAIT_COUNT; k++) {
                CHECK_EQ_INT(q->sprites[k], p->sprites[k]);
            }
            CHECK_EQ_STR(
                q->text != nullptr ? q->text : "",
                p->text != nullptr ? p->text : "");
            CHECK_EQ_INT(q->removes_note, p->removes_note);
        }
    }
}

static void M_Visit(void *const user, const char *const name)
{
    M_VISIT *const visit = user;
    if (!Str_StartsWith(name, "msg") || !Str_EndsWith(name, ".dat")) {
        return;
    }
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(visit->files, name, VFS_IN_MEMORY, &reader), LOG_LEVEL_ERROR));
    MSG_FILE file;
    const RESULT loaded = Msg_Load(&reader, visit->limits, &file);
    Reader_Close(&reader);
    if (!Result_Log(loaded, LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot load %s", name);
    }
    MSG_FILE reread;
    MsgCheck_Reread(&file, visit->limits, &reread);
    MsgCheck_Same(&file, &reread);
    Msg_Free(&reread);
    Msg_Free(&file);
    visit->count++;
}

int32_t MsgCheck_RereadAll(VFS *const files, const MSG_LIMITS *const limits)
{
    M_VISIT visit = {
        .files = files,
        .limits = limits,
    };
    Vfs_List(files, "", M_Visit, &visit);
    return visit.count;
}
