#include "th07/assets/translator/apply.h"

#include "core/base/utils.h"
#include "stg/translator/script.h"

// Lists the scripts that the translator edits.
static const char *const m_Paths[] = {
    "data/msg1.dat",   "data/msg2.dat",   "data/msg3.dat",  "data/msg4.dat",
    "data/msg5.dat",   "data/msg6.dat",   "data/msg7.dat",  "data/msg8.dat",
    "data/end00.end",  "data/end00b.end", "data/end01.end", "data/end10.end",
    "data/end10b.end", "data/end11.end",  "data/end20.end", "data/end20b.end",
    "data/end21.end",
};

static const TRANSLATOR_SCRIPT_MSG_FORMAT m_MsgFormat = {
    .line = MSG_OP_LINE,
    .nameplate = MSG_OP_NAMEPLATE,
    .line_count = MSG_LINE_COUNT,
    .is_final = Msg_IsFinalOp,
};

static const TRANSLATION *m_Translation;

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
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Translation, path);
    TranslatorScript_ApplyMsg(msg->scripts, msg->count, file, m_MsgFormat);
}

uint8_t *Translator_EditEnding(
    const char *const path, const uint8_t *const data, const size_t size,
    size_t *const out_size)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(m_Translation, path);
    return TranslatorScript_ApplyEnd(data, size, file, out_size);
}
