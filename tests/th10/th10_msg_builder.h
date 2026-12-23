#pragma once

// Builds dialogue files (.msg) for tests: the script count, an entry per
// script and the scripts' instructions, with texts coded as the game codes
// them.

#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

#define TH10_MSG_MAX_SCRIPTS 4

typedef struct {
    WRITER writer;
    int32_t count;
    size_t offsets[TH10_MSG_MAX_SCRIPTS];
    int32_t next; // the script that MsgBuilder_NextScript starts
} TH10_MSG_BUILDER;

// Opens a file of count scripts, and starts the first.
void MsgBuilder_Init(TH10_MSG_BUILDER *b, int32_t count);

// Starts the next script at the end of the file.
void MsgBuilder_NextScript(TH10_MSG_BUILDER *b);

// Puts an instruction of opcode at time with size bytes of args.
void MsgBuilder_Instr(
    TH10_MSG_BUILDER *b, uint16_t time, uint8_t opcode, const void *args,
    uint8_t size);

// Puts an instruction of opcode at time with value as its argument.
void MsgBuilder_Value(
    TH10_MSG_BUILDER *b, uint16_t time, uint8_t opcode, int32_t value);

// Puts a text instruction of opcode at frame 0 with text and its NUL.
void MsgBuilder_Text(TH10_MSG_BUILDER *b, uint8_t opcode, const char *text);

// Returns the bytes of the file and their size in size, and closes the
// builder. Allocator_Free(&g_HeapAllocator, bytes, *size) frees them.
uint8_t *MsgBuilder_Build(TH10_MSG_BUILDER *b, size_t *size);

// Writes the file as name in directory and closes the builder.
void MsgBuilder_WriteFile(
    TH10_MSG_BUILDER *b, const char *directory, const char *name);
