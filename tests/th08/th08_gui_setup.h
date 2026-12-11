#pragma once

// Sets up th08/gui for tests: its files on test sprites, the game state,
// and the files of the modules that load the ANMs it draws from.

#include "tests/msg_builder.h"
#include "tests/th08/th08_anm_builder.h"
#include "th08/gui.h"

#include "core/base/result.h"
#include "stg/chain.h"

#include <stdint.h>

// The label that the scripts of GuiSetup_WriteAnm show sprite 1 at.
#define GUI_SETUP_LABEL 5
#define GUI_SETUP_SHOOT 0x1
#define GUI_SETUP_UP 0x10
#define GUI_SETUP_DOWN 0x20
#define GUI_SETUP_SKIP 0x100

// Writes the data directory of case_name with msg as every dialogue file.
// Returns the directory, valid until GuiSetup_TearDown.
const char *GuiSetup_WriteData(const char *case_name, const MSG_BUILDER *msg);

// Adds an ANM of sprites 16, 16, 200, 300, 16 and 16 wide to builder, then
// 16 wide ones up to sprite count - 1.
ANM_BUILDER_ANM *GuiSetup_AddAnm(ANM_BUILDER *builder, int32_t count);

// Adds script id, which shows sprite 0, stops, and shows sprite 1 at
// GUI_SETUP_LABEL.
void GuiSetup_AddScript(ANM_BUILDER_ANM *anm, int32_t id);

// Writes builder as name in the data directory.
void GuiSetup_WriteBuilder(const ANM_BUILDER *builder, const char *name);

// Writes the ANM of GuiSetup_AddAnm with 6 sprites and the given scripts,
// each as GuiSetup_AddScript adds it.
void GuiSetup_WriteAnm(const char *name, const int32_t *scripts, int32_t count);

// Starts the recording renderer, opens the written data, loads ascii.anm,
// text.anm, capture.anm and the four faces, and resets the game state to
// stage, Normal and the barrier team.
void GuiSetup_Start(int32_t stage);

// Writes the data, starts and registers the interface.
RESULT GuiSetup_SetUpStage(
    const char *case_name, int32_t stage, const MSG_BUILDER *msg);

// Like GuiSetup_SetUpStage; a failed register is fatal.
void GuiSetup_SetUp(
    const char *case_name, int32_t stage, const MSG_BUILDER *msg);

void GuiSetup_TearDown(void);

// Runs Gui_Update in the gui's slot of the update chain and keeps its
// result for GuiSetup_Result.
CHAIN_STATUS GuiSetup_Calc(void *arg);

// Returns what the last gui update returned.
GUI_RESULT GuiSetup_Result(void);

// Runs the update chain for frames frames.
void GuiSetup_Run(int32_t frames);

// Holds the play buttons of word from the next frame.
void GuiSetup_Press(uint16_t word);

// Appends an instruction of opcode whose argument is text, stored xor
// 0x77 as th08 stores it (ops 16, 19 and 20).
void GuiSetup_OpText(
    MSG_BUILDER *msg, int32_t script, uint16_t time, uint8_t opcode,
    const char *text);

// Appends a line instruction (op 3) of who, line index and ASCII text,
// stored as th08 stores it.
void GuiSetup_OpLine(
    MSG_BUILDER *msg, int32_t script, uint16_t time, int16_t who, int16_t index,
    const char *text);
