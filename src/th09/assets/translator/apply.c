#include "th09/assets/translator/apply.h"

#include "th09/saves.h"
#include "th09/scenes/ending.h"

#include "core/base/memory.h"
#include "stg/msg.h"
#include "stg/translator/script.h"

#include <stdio.h>

#define M_PATH_SIZE 32

// The opcode of an auto line, which holds the box's next line.
#define M_OP_TEXT 16

// The opcodes that end a box of auto lines.
#define M_OP_WAIT 4
#define M_OP_WAIT_FOR 15

static bool M_IsAutoLine(const uint8_t opcode)
{
    return opcode == M_OP_TEXT;
}

static bool M_IsAutoEnd(const uint8_t opcode)
{
    return opcode == M_OP_WAIT || opcode == M_OP_WAIT_FOR;
}

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_MsgFormat = {
    .line = TRANSLATOR_SCRIPT_NO_OPCODE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = 2,
    .is_final = Msg_IsFinalOp,
    .is_auto_line = M_IsAutoLine,
    .is_auto_end = M_IsAutoEnd,
};

static const TRANSLATION *m_Translation;

void Translator_Init(const TRANSLATION *const translation)
{
    m_Translation = translation;
    char path[M_PATH_SIZE];
    for (int32_t character = 0; character < SCORE_CHARACTER_COUNT;
         character++) {
        snprintf(path, sizeof(path), "pl%02d.msg", (int)character);
        Translation_FindFile(translation, path);
        snprintf(path, sizeof(path), "pl%02d_match.msg", (int)character);
        Translation_FindFile(translation, path);
    }
    for (int32_t i = 0; i < ENDING_COUNT; i++) {
        Translation_FindFile(translation, g_EndingPaths[i]);
    }
}

void Translator_Free(void)
{
    m_Translation = nullptr;
}

RESULT Translator_EditMsg(
    const char *const path, const uint8_t *const data, const size_t size,
    uint8_t **const out, size_t *const out_size)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Translation, path);
    if (file == nullptr) {
        *out = Mem_Dup(data, size);
        *out_size = size;
        return OK;
    }
    return TranslatorScript_ApplyCipheredMsg(
        data, size, file, m_MsgFormat, out, out_size);
}

uint8_t *Translator_EditEnding(
    const char *const path, const uint8_t *const data, const size_t size,
    size_t *const out_size)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Translation, path);
    return TranslatorScript_ApplyEnd(data, size, file, out_size);
}
