#include "tests/th08/th08_gui_setup.h"

#include "tests/gfx_recorder.h"
#include "tests/test_dir.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_anm_builder.h"
#include "tests/th08/th08_data.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/playfield.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/chain.h"

#include <string.h>

#define M_SPRITE_OP 3
#define M_STOP_OP 20
#define M_LABEL_OP 21
#define M_TEXT_KEY 0x77
#define M_FACE_SLOT 0x11 // and the next three

static const TH08_DATA_FILE m_Version = { "th08_0100d.ver", "0100d" };
static char *m_Directory;
static GUI_RESULT m_Result;

// The dialogue files of each stage and team, and the text ANMs of each
// stage.
static const char *const m_MsgPaths[] = {
    "msg1a.dat",  "msg1b.dat",  "msg1c.dat",  "msg1d.dat",  "msg2a.dat",
    "msg2b.dat",  "msg2c.dat",  "msg2d.dat",  "msg3a.dat",  "msg3b.dat",
    "msg3c.dat",  "msg3d.dat",  "msg4dm.dat", "msg4ab.dat", "msg4ac.dat",
    "msg4ba.dat", "msg4bd.dat", "msg5a.dat",  "msg5b.dat",  "msg5c.dat",
    "msg5d.dat",  "msg6a.dat",  "msg6b.dat",  "msg6c.dat",  "msg6d.dat",
    "msg7a.dat",  "msg7b.dat",  "msg7c.dat",  "msg7d.dat",  "msg8a.dat",
    "msg8b.dat",  "msg8c.dat",  "msg8d.dat",
};

static const char *const m_TextPaths[] = {
    "stg1txt.anm", "stg2txt.anm", "stg3txt.anm", "stg4atxt.anm", "stg4btxt.anm",
    "stg5txt.anm", "stg6txt.anm", "stg7txt.anm", "stg8txt.anm",
};

ANM_BUILDER_ANM *GuiSetup_AddAnm(
    ANM_BUILDER *const builder, const int32_t count)
{
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(builder, 512, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 1, 16.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 2, 0.0f, 16.0f, 200.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 3, 0.0f, 32.0f, 300.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 4, 32.0f, 0.0f, 16.0f, 16.0f);
    AnmBuilder_AddSprite(anm, 5, 48.0f, 0.0f, 16.0f, 16.0f);
    for (int32_t i = 6; i < count; i++) {
        AnmBuilder_AddSprite(anm, i, 64.0f, 0.0f, 16.0f, 16.0f);
    }
    return anm;
}

void GuiSetup_AddScript(ANM_BUILDER_ANM *const anm, const int32_t id)
{
    const int32_t script = AnmBuilder_BeginScript(anm, id);
    const uint32_t first = 0;
    const uint32_t second = 1;
    const uint32_t label = GUI_SETUP_LABEL;
    AnmBuilder_Instr(anm, script, M_SPRITE_OP, 0, 0, &first, 1);
    AnmBuilder_Instr(anm, script, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_Instr(anm, script, M_LABEL_OP, 0, 0, &label, 1);
    AnmBuilder_Instr(anm, script, M_SPRITE_OP, 0, 0, &second, 1);
    AnmBuilder_Instr(anm, script, M_STOP_OP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
}

void GuiSetup_WriteBuilder(
    const ANM_BUILDER *const builder, const char *const name)
{
    AnmBuilder_WriteFile(builder, m_Directory, name);
}

// Writes name with count sprites and scripts 0 to script_count - 1.
static void M_WriteAnm(
    const char *const name, const int32_t count, const int32_t script_count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder, count);
    for (int32_t i = 0; i < script_count; i++) {
        GuiSetup_AddScript(anm, i);
    }
    GuiSetup_WriteBuilder(&builder, name);
}

void GuiSetup_WriteAnm(
    const char *const name, const int32_t *const scripts, const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = GuiSetup_AddAnm(&builder, 6);
    for (int32_t i = 0; i < count; i++) {
        GuiSetup_AddScript(anm, scripts[i]);
    }
    GuiSetup_WriteBuilder(&builder, name);
}

const char *GuiSetup_WriteData(
    const char *const case_name, const MSG_BUILDER *const msg)
{
    m_Directory = TestDir_Prepare(case_name);
    Th08Data_WriteArchive(m_Directory, &m_Version, 1);
    Th08Data_WriteMusic(m_Directory, nullptr, 0);
    // The HUD scripts from 0x600 and the art up to sprite 0x61f.
    M_WriteAnm("front.anm", 0x20, 0x10);
    // The time under the title at 0x630 and the clock at 0x632.
    M_WriteAnm("times.anm", 12, 3);
    // The loading icon at 0x640.
    M_WriteAnm("loading00.anm", 6, 1);
    // The clock step at 3, the difficulty at 0x19 and the overlay at 0x1a,
    // with the sprites of the difficulties up to 0x120.
    M_WriteAnm("ascii.anm", 0x121, 0x1b);
    // The lines at 0x700 and 0x701.
    M_WriteAnm("text.anm", 6, 2);
    // The loading bar, its trail and the tiles from 0x725.
    M_WriteAnm("capture.anm", 6, 5);
    // The portraits from 0x840.
    M_WriteAnm("face.anm", 6, 4);
    for (size_t i = 0; i < ARRAY_SIZE(m_TextPaths); i++) {
        // The track titles from 0x800 and the song titles from 0x803.
        M_WriteAnm(m_TextPaths[i], 6, 4);
    }
    static uint8_t bytes[MSG_BUILDER_MAX_SIZE];
    const size_t size = MsgBuilder_Build(msg, bytes);
    for (size_t i = 0; i < ARRAY_SIZE(m_MsgPaths); i++) {
        Th08Data_WriteFile(m_Directory, m_MsgPaths[i], bytes, size);
    }
    return m_Directory;
}

void GuiSetup_Start(const int32_t stage)
{
    GfxRecorder_Start();
    ASSERT(Result_Log(Th08Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    ASSERT(Result_Log(Anm_Load(1, "ascii.anm", 0), LOG_LEVEL_ERROR));
    ASSERT(Result_Log(Anm_Load(0, "text.anm", 0x700), LOG_LEVEL_ERROR));
    const RESULT capture =
        Anm_Load(ASCII_CAPTURE_SLOT, "capture.anm", ASCII_CAPTURE_SPRITE);
    ASSERT(Result_Log(capture, LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < MSG_PORTRAIT_COUNT; i++) {
        const RESULT face =
            Anm_Load(M_FACE_SLOT + i, "face.anm", GUI_FACE_FIRST_SPRITE(i));
        ASSERT(Result_Log(face, LOG_LEVEL_ERROR));
    }
    Chain_Init();
    memset(&m_Result, 0, sizeof(m_Result));
    Playfield_Reset();
    Playfield_Update();
    Progress_Reset();
    Session_Reset();
    Session_SetStage(stage);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Buttons_Clear();
    Buttons_ClearPlay();
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Stage.state, 0, sizeof(fake_Stage.state));
    GameTime_Resume();
    Sound_Reset();
}

RESULT GuiSetup_SetUpStage(
    const char *const case_name, const int32_t stage,
    const MSG_BUILDER *const msg)
{
    GuiSetup_WriteData(case_name, msg);
    GuiSetup_Start(stage);
    return Gui_Register(GuiSetup_Calc);
}

void GuiSetup_SetUp(
    const char *const case_name, const int32_t stage,
    const MSG_BUILDER *const msg)
{
    ASSERT(Result_Log(
        GuiSetup_SetUpStage(case_name, stage, msg), LOG_LEVEL_ERROR));
}

void GuiSetup_TearDown(void)
{
    Chain_Shutdown();
    // Drops a copy a test left pending, as no texture is loaded then.
    Anm_Free(ASCII_CAPTURE_SLOT);
    ASSERT(IS_OK(Anm_MakeScreenCopy()));
    Anm_Shutdown();
    Th08Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
    m_Directory = nullptr;
}

CHAIN_STATUS GuiSetup_Calc(void *const arg)
{
    m_Result = Gui_Update();
    return CHAIN_CONTINUE;
}

GUI_RESULT GuiSetup_Result(void)
{
    return m_Result;
}

void GuiSetup_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

void GuiSetup_Press(const uint16_t word)
{
    Buttons_Play(word);
}

// Copies text xor the key of th08's texts, with its NUL, to out.
static uint8_t M_Encode(uint8_t *const out, const char *const text)
{
    const size_t length = strlen(text) + 1;
    ASSERT(length <= 64);
    for (size_t i = 0; i < length; i++) {
        out[i] = (uint8_t)text[i] ^ M_TEXT_KEY;
    }
    return (uint8_t)length;
}

void GuiSetup_OpText(
    MSG_BUILDER *const msg, const int32_t script, const uint16_t time,
    const uint8_t opcode, const char *const text)
{
    uint8_t args[64];
    const uint8_t size = M_Encode(args, text);
    MsgBuilder_Instr(msg, script, time, opcode, args, size);
}

void GuiSetup_OpLine(
    MSG_BUILDER *const msg, const int32_t script, const uint16_t time,
    const int16_t who, const int16_t index, const char *const text)
{
    uint8_t args[68];
    memcpy(&args[0], &who, 2);
    memcpy(&args[2], &index, 2);
    const uint8_t size = M_Encode(&args[4], text);
    MsgBuilder_Instr(msg, script, time, MSG_OP_LINE, args, (uint8_t)(size + 4));
}
