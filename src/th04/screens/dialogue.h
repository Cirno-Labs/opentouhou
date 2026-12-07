#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "core/vfs.h"

typedef struct DIALOGUE_SCRIPT DIALOGUE_SCRIPT;
typedef struct DIALOGUE_DATA DIALOGUE_DATA;

typedef struct {
    const DIALOGUE_SCRIPT *stage[CHARACTER_COUNT][7];
    const DIALOGUE_SCRIPT *bad[CHARACTER_COUNT];
    const DIALOGUE_DATA *data;
} DIALOGUE_ASSETS;

// Preloads all normal, Extra and bad-ending dialogue commands, portraits,
// pattern banks and glyphs. Uses canonical CP932 encoding of bounded UTF-8
// scripts and retains two-byte text units and original input poll points.
// Resolves resource names from at most twelve CP932 bytes to UTF-8.
// Requires 128 by 128 alpha/color portraits within six player, four normal
// boss or three Extra slots.
// Leaves out empty on failure and releases partial allocations.
RESULT Dialogue_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    DIALOGUE_ASSETS *out);

// Requires Dialogue_End and Gameplay_End before releasing borrowed banks.
void Dialogue_Free(DIALOGUE_ASSETS *assets, const ALLOCATOR *allocator);

// Starts fresh MAIN dialogue state. Borrows assets, the resident clock and
// shared input latch until End. Requires active Gameplay and text services.
// Performs no input polling or asset I/O.
void Dialogue_Begin(
    const DIALOGUE_ASSETS *assets, WAIT_CLOCK *clock, INPUT_FRAME *input);

// Starts one dialogue call on the displayed page. Resumes the current script
// cursor when reused; replacing it discards that cursor. Retains text cursor,
// speaker, numeric default and Extra's byte exit counter across calls.
void Dialogue_Start(const DIALOGUE_SCRIPT *script);

// Drains ready work through the next original wait or completion. Uses the
// shared live numeric default and exact reset/sense pairs. Retains completion
// until Start or End. Failure retains preceding effects and permits only End.
// Resolves absolute CDG aliases within loaded portrait bindings. Reports
// aliases to unrelated Gameplay CDGs as unsupported.
RESULT Dialogue_Update(const INPUT_SAMPLE *sample, bool *complete);

// Drops borrows before Gameplay_End, then assets/font/arena release. Does
// not erase text or change session, audio processes, clock or shared input.
void Dialogue_End(void);
