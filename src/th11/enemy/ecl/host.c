#include "th11/enemy/ecl/host.h"

#include "th11/enemy/ecl/vars.h"

#include "core/base/log.h"

static ECL_STEP M_Execute(
    void *const context, ECL_SCRIPT *const script, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case 0x151:
    case 0x152:
    case 0x153:
    case 0x158:
    case 0x16d:
    case 0x190:
    case 0x191:
    case 0x192:
    case 0x193:
    case 0x194:
    case 0x195:
    case 0x196:
    case 0x197:
    case 0x198:
    case 0x199:
    case 0x19a:
    case 0x19b:
    case 0x19c:
    case 0x19d:
    case 0x19e:
    case 0x19f:
    case 0x1a0:
    case 0x1a1:
    case 0x1a2:
    case 0x1a3:
    case 0x1a4:
    case 0x1a5:
    case 0x1a6:
    case 0x1a7:
    case 0x1a8:
    case 0x1a9:
    case 0x1aa:
    case 0x1ab:
    case 0x1ac:
    case 0x1ad:
    case 0x1af:
    case 0x1b0:
    case 0x1b1:
    case 0x1b2:
    case 0x1b3:
    case 0x1b4:
    case 0x1b5:
    case 0x1b6:
    case 0x1b7:
    case 0x1b8:
    case 0x1b9:
    case 0x1bb:
    case 0x1bc:
    case 0x1bd:
    case 0x1be:
    case 0x1bf:
    case 0x1c0:
    case 0x1c1:
        LOG_FATAL(
            "TH11 enemy ECL opcode 0x%04x is not implemented yet",
            (uint16_t)instr->opcode);
    default:
        return ECL_STEP_NEXT;
    }
}

static int32_t M_ReadInt(void *const context, const int32_t reference)
{
    return EnemyEcl_ReadGlobalInt(context, reference);
}

static int32_t *M_IntPointer(void *const context, const int32_t reference)
{
    return EnemyEcl_GlobalIntPointer(context, reference);
}

static float M_ReadFloat(void *const context, const int32_t reference)
{
    return EnemyEcl_ReadGlobalFloat(context, reference);
}

static float *M_FloatPointer(void *const context, const int32_t reference)
{
    return EnemyEcl_GlobalFloatPointer(context, reference);
}

const ECL_HOST g_EclEnemyHost = {
    .execute = M_Execute,
    .read_int = M_ReadInt,
    .int_pointer = M_IntPointer,
    .read_float = M_ReadFloat,
    .float_pointer = M_FloatPointer,
};
