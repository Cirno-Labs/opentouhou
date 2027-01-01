#pragma once

#include "stg/msg.h"

// Checks that Msg_Write keeps what Msg_Load reads: a dialogue file written
// and read back holds the same script.

// Writes file under limits and reads the bytes back into out.
void MsgCheck_Reread(
    const MSG_FILE *file, const MSG_LIMITS *limits, MSG_FILE *out);

// Checks that a and b hold the same scripts: every field that Msg_Load
// reads of every instruction.
void MsgCheck_Same(const MSG_FILE *a, const MSG_FILE *b);
