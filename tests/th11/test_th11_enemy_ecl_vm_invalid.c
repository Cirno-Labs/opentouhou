#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_ecl_builder.h"
#include "th11/enemy/ecl/vm.h"

#include "core/base/memory.h"

static uint8_t m_Bytes[256];
static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

TEST(terminating_the_current_thread_cannot_advance_a_null_instruction)
{
    TH11_ECL_INSTR body[] = {
        {
            .opcode = ECL_OP_KILL_CHILD,
            .arg_count = 1,
            .word_count = 1,
            .words = { { .i = -1 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    if (getenv("TH11_ECL_INVALID_TRACE") != nullptr) {
        body[0] = (TH11_ECL_INSTR) {
            .opcode = ECL_OP_DEBUG_PRINT,
            .arg_count = 1,
            .word_count = 2,
            .words = { { .i = 4 }, { .i = 0x78787878 } },
        };
    }
    const TH11_ECL_SUB subs[] = { { "main", body, 2 } };
    char *const directory = TestDir_Prepare("ecl_invalid");
    Th11Data_WriteArchive(directory, &m_Version, 1);
    const size_t size =
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1);
    Th11Data_WriteFile(directory, "stage01.ecl", m_Bytes, size);
    CHECK(Result_Log(Th11Data_Mount(directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    CHECK(Result_Log(EnemyEcl_Load(1), LOG_LEVEL_ERROR));
    ECL_SCRIPT script;
    CHECK(Result_Log(
        EnemyEcl_CreateScript(&script, 0, 1, &g_EclBaseHost), LOG_LEVEL_ERROR));
    EnemyEcl_RunScript(&script, 1);
    EnemyEcl_DestroyScript(&script);
    EnemyEcl_Free();
    GfxRecorder_Stop();
    Th11Data_Unmount();
    Mem_Free(directory);
}
