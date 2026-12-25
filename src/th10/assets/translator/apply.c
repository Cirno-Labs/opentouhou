#include "th10/assets/translator/apply.h"

#include "th10/gui/msg.h"
#include "th10/scenes/ending.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/translator/script.h"

// Lists the scripts that the translator edits.
static const char *const m_Paths[] = {
    "st01_00.msg", "st01_01.msg", "st02_00.msg", "st02_01.msg", "st03_00.msg",
    "st03_01.msg", "st04_00.msg", "st04_01.msg", "st05_00.msg", "st05_01.msg",
    "st06_00.msg", "st06_01.msg", "st07_00.msg", "st07_01.msg", "e00.msg",
    "e01.msg",     "e02.msg",     "e03.msg",     "e04.msg",     "e05.msg",
    "e06.msg",     "e07.msg",     "e08.msg",     "e09.msg",     "e10.msg",
    "e11.msg",
};

static const TRANSLATION *m_Translation;

static bool M_IsFinalOp(const uint8_t opcode)
{
    return opcode == GUI_MSG_OP_END;
}

static bool M_IsDialogueLineOp(const uint8_t opcode)
{
    return opcode == GUI_MSG_OP_TEXT;
}

// Returns whether opcode ends a box of dialogue lines: a change of speaker
// or a wait.
static bool M_IsDialogueEndOp(const uint8_t opcode)
{
    return opcode == GUI_MSG_OP_FOCUS_PLAYER || opcode == GUI_MSG_OP_FOCUS_BOSS
        || opcode == GUI_MSG_OP_WAIT;
}

static bool M_IsEndingLineOp(const uint8_t opcode)
{
    return opcode == ENDING_OP_TEXT;
}

// Returns whether opcode ends a box of ending lines: a wait or a change of
// color.
static bool M_IsEndingEndOp(const uint8_t opcode)
{
    return opcode == ENDING_OP_WAIT || opcode == ENDING_OP_WAIT_PAGE
        || opcode == ENDING_OP_TEXT_COLOR;
}

// A box of dialogue holds the speaker's two lines.
static const TRANSLATOR_SCRIPT_MSG_FORMAT m_MsgFormat = {
    .line = TRANSLATOR_SCRIPT_NO_OPCODE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = 2,
    .is_final = M_IsFinalOp,
    .is_auto_line = M_IsDialogueLineOp,
    .is_auto_end = M_IsDialogueEndOp,
};

// A box of an ending holds at most the five lines of a page.
static const TRANSLATOR_SCRIPT_MSG_FORMAT m_EndingFormat = {
    .line = TRANSLATOR_SCRIPT_NO_OPCODE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = 5,
    .is_final = M_IsFinalOp,
    .is_auto_line = M_IsEndingLineOp,
    .is_auto_end = M_IsEndingEndOp,
};

// Returns a copy of data with the edits of path applied as format reads
// them, or a plain copy when they do not apply.
static uint8_t *M_Edit(
    const char *const path, const uint8_t *const data, const size_t size,
    const TRANSLATOR_SCRIPT_MSG_FORMAT format, size_t *const out_size)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Translation, path);
    uint8_t *edited = nullptr;
    if (file != nullptr
        && Result_Log(
            TranslatorScript_ApplyCipheredMsg(
                data, size, file, format, &edited, out_size),
            LOG_LEVEL_WARNING)) {
        return edited;
    }
    *out_size = size;
    return Mem_Dup(data, size);
}

void Translator_Init(const TRANSLATION *const translation)
{
    m_Translation = translation;
    for (size_t i = 0; i < ARRAY_SIZE(m_Paths); i++) {
        Translation_FindFile(translation, m_Paths[i]);
    }
}

void Translator_Free(void)
{
    m_Translation = nullptr;
}

uint8_t *Translator_EditMsg(
    const char *const path, const uint8_t *const data, const size_t size,
    size_t *const out_size)
{
    return M_Edit(path, data, size, m_MsgFormat, out_size);
}

uint8_t *Translator_EditEnding(
    const char *const path, const uint8_t *const data, const size_t size,
    size_t *const out_size)
{
    return M_Edit(path, data, size, m_EndingFormat, out_size);
}
