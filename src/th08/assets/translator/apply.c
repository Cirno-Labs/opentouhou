#include "th08/assets/translator/apply.h"

#include "core/base/utils.h"
#include "stg/translator/script.h"

#include <string.h>

// Lists the scripts that the translator edits, by file name only, as the
// game's archive keeps its files flat.
static const char *const m_Paths[] = {
    "msg1a.dat",  "msg1b.dat",  "msg1c.dat",  "msg1d.dat",  "msg2a.dat",
    "msg2b.dat",  "msg2c.dat",  "msg2d.dat",  "msg3a.dat",  "msg3b.dat",
    "msg3c.dat",  "msg3d.dat",  "msg4ab.dat", "msg4ac.dat", "msg4ba.dat",
    "msg4bd.dat", "msg4dm.dat", "msg5a.dat",  "msg5b.dat",  "msg5c.dat",
    "msg5d.dat",  "msg6a.dat",  "msg6b.dat",  "msg6c.dat",  "msg6d.dat",
    "msg7a.dat",  "msg7b.dat",  "msg7c.dat",  "msg7d.dat",  "msg8a.dat",
    "msg8b.dat",  "msg8c.dat",  "msg8d.dat",  "end00a.end", "end00b.end",
    "end00c.end", "end01a.end", "end01b.end", "end01c.end", "end02a.end",
    "end02b.end", "end02c.end", "end03a.end", "end03b.end", "end03c.end",
};

// Returns whether opcode writes the speaker's next line.
static bool M_IsAutoLineOp(const uint8_t opcode)
{
    return opcode == MSG_OP_TEXT || opcode == MSG_OP_FIRST_CHOICE
        || opcode == MSG_OP_SECOND_CHOICE;
}

// Returns whether opcode ends a box of such lines.
static bool M_IsAutoEndOp(const uint8_t opcode)
{
    return opcode == MSG_OP_WAIT || opcode == MSG_OP_SPEAKER;
}

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_MsgFormat = {
    .line = MSG_OP_LINE,
    .nameplate = TRANSLATOR_SCRIPT_NO_OPCODE,
    .line_count = MSG_LINE_COUNT,
    .is_final = Msg_IsFinalOp,
    .is_auto_line = M_IsAutoLineOp,
    .is_auto_end = M_IsAutoEndOp,
};

static const TRANSLATION *m_Translation;

// Returns the edits of the file at path, found by its file name.
static const TRANSLATION_FILE *M_FindFile(const char *const path)
{
    const char *const slash = strrchr(path, '/');
    return Translation_FindFile(
        m_Translation, slash != nullptr ? slash + 1 : path);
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

void Translator_EditMsg(const char *const path, MSG_FILE *const msg)
{
    const TRANSLATION_FILE *const file = M_FindFile(path);
    TranslatorScript_ApplyMsg(msg->scripts, msg->count, file, m_MsgFormat);
}

uint8_t *Translator_EditEnding(
    const char *const path, const uint8_t *const data, const size_t size,
    size_t *const out_size)
{
    const TRANSLATION_FILE *const file = M_FindFile(path);
    return TranslatorScript_ApplyEnd(data, size, file, out_size);
}
