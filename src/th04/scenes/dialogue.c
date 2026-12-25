#include "th04/scenes/dialogue.h"

#include "th04/assets/loaders/scripts.h"
#include "th04/assets/loaders/sprite_assets.h"
#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/fade.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/transition.h"
#include "th04/wait.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/string.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/glyphs.h"
#include "pc98/zun/palette.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    DIALOGUE_IDLE,
    DIALOGUE_PREPARE,
    DIALOGUE_BOX_WAIT,
    DIALOGUE_RUN,
    DIALOGUE_COMMAND_WAIT,
    DIALOGUE_TEXT_WAIT,
    DIALOGUE_FADING,
    DIALOGUE_RELEASE,
    DIALOGUE_PRESS,
    DIALOGUE_SHAKING,
    DIALOGUE_POST_WAIT,
    DIALOGUE_DONE,
} DIALOGUE_PHASE;

static const uint8_t m_StageFaces[CHARACTER_COUNT][7] = {
    { 4, 5, 6, 3, 7, 8, 9 },
    { 4, 5, 6, 2, 7, 8, 9 },
};

static const uint16_t m_BoxTiles[3][4] = {
    { 0x8888, 0x4444, 0x2222, 0x1111 },
    { 0xcccc, 0x6666, 0x3333, 0x9999 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

static struct {
    const DIALOGUE_ASSETS *assets;
    const DIALOGUE_SCRIPT *script;
    const DIALOGUE_COMMAND *command;
    const SPRITE_BANK *boss_faces;
    WAIT wait;
    FADE fade;
    DIALOGUE_PHASE phase;
    int32_t cursor;
    int16_t x;
    int16_t y;
    int16_t number_default;
    int16_t values[3];
    int16_t timeout;
    int16_t elapsed;
    int16_t shake_step;
    CHARACTER face_character;
    STAGE face_stage;
    uint8_t side;
    uint8_t box_tile;
    uint8_t front_page;
    uint8_t back_page;
    uint8_t extra_exits;
    bool box;
    bool faces_initialized;
    bool player_faces_bound;
    bool boss_faces_bound;
    bool failed;
} m_Dialogue;

static void M_BoxTile(
    const uint16_t left, const uint16_t top, const uint8_t tile)
{
    for (uint16_t row = 0; row < 48; row++) {
        const uint16_t pattern = m_BoxTiles[tile][row & 3];
        for (uint16_t x = 0; x < 320; x++) {
            const uint8_t bits = (uint8_t)(pattern >> ((x & 8) != 0 ? 8 : 0));
            if ((bits & (0x80 >> (x & 7))) != 0) {
                Video_WritePixel((top + row) * VIDEO_WIDTH + left + x, 0, 1);
            }
        }
    }
}

static void M_Boxes(void)
{
    M_BoxTile(48, 192, m_Dialogue.box_tile);
    M_BoxTile(80, 320, m_Dialogue.box_tile);
    Wait_Delay(&m_Dialogue.wait, 12);
    m_Dialogue.phase = DIALOGUE_BOX_WAIT;
}

static void M_Poll(const INPUT_SAMPLE *const sample, const DIALOGUE_PHASE phase)
{
    Input_KeepSample(sample);
    Wait_Delay(&m_Dialogue.wait, 1);
    m_Dialogue.phase = phase;
}

static void M_Stop(void)
{
    if (m_Dialogue.box) {
        m_Dialogue.box = false;
        m_Dialogue.phase = DIALOGUE_RUN;
        return;
    }
    Transition_ClearText();
    m_Dialogue.player_faces_bound = false;
    if (m_Dialogue.script->stage == STAGE_EXTRA) {
        const uint8_t previous = m_Dialogue.extra_exits++;
        m_Dialogue.boss_faces =
            &m_Dialogue.assets->data->faces[previous == 0 ? 10 : 11];
        m_Dialogue.boss_faces_bound = true;
    }
    Video_AccessPage(m_Dialogue.back_page);
    Wait_Delay(&m_Dialogue.wait, 1);
    m_Dialogue.phase = DIALOGUE_POST_WAIT;
}

static RESULT M_AfterCommand(void)
{
    switch (m_Dialogue.command->kind) {
    case DIALOGUE_TONE:
        Palette_SetTone(m_Dialogue.values[0]);
        break;
    case DIALOGUE_FACE: {
        const int16_t left = m_Dialogue.side == 0 ? 32 : 288;
        const int16_t top = m_Dialogue.side == 0 ? 240 : 112;
        Video_AccessPage(m_Dialogue.front_page);
        Video_CopyRect(m_Dialogue.back_page, left, top, 128, 128, left, top);
        if (m_Dialogue.values[0] != 255) {
            const uint16_t slot = (uint16_t)(m_Dialogue.values[0]
                                             + (m_Dialogue.side == 0 ? 2 : 8));
            const SPRITE_BANK *const player =
                &m_Dialogue.assets->data->faces[m_Dialogue.script->character];
            const SPRITE_BANK *bank = nullptr;
            uint16_t image = 0;
            if (m_Dialogue.player_faces_bound && slot >= 2
                && slot < 2 + player->count) {
                bank = player;
                image = slot - 2;
            } else if (
                m_Dialogue.boss_faces_bound && slot >= 8
                && slot < 8 + m_Dialogue.boss_faces->count) {
                bank = m_Dialogue.boss_faces;
                image = slot - 8;
            }
            FAIL_IF(
                bank == nullptr,
                "Dialogue selector is outside loaded portrait bindings");
            Draw_Sprite(bank, image, left, top);
        }
        break;
    }
    case DIALOGUE_SPRITE: {
        FAIL_IF(
            m_Dialogue.values[1] < 0 || m_Dialogue.values[1] >= 400
                || m_Dialogue.values[2] < 0 || m_Dialogue.values[2] >= 256,
            "Invalid dialogue sprite destination or pattern");
        const BFNT_PATTERN_IMAGE image =
            Gameplay_GetPatterns()[m_Dialogue.values[2]];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Dialogue references an unbound pattern");
        Draw_PackedPattern(
            image.bank, image.image, m_Dialogue.values[0], m_Dialogue.values[1],
            true);
        break;
    }
    default:
        return FAIL("Invalid delayed dialogue command");
    }
    m_Dialogue.phase = DIALOGUE_RUN;
    return OK;
}

static RESULT M_Command(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        m_Dialogue.cursor >= m_Dialogue.script->count,
        "Dialogue ended without an outer stop command");
    const DIALOGUE_COMMAND *const command =
        &m_Dialogue.script->commands[m_Dialogue.cursor];
    if (command->poll) {
        Input_KeepSample(sample);
    }
    m_Dialogue.cursor++;
    m_Dialogue.command = command;
    if (command->set_default) {
        m_Dialogue.number_default = command->fallback;
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Dialogue.values); i++) {
        m_Dialogue.values[i] = command->parameters[i].present
            ? command->parameters[i].value
            : m_Dialogue.number_default;
    }
    switch (command->kind) {
    case DIALOGUE_SKIP:
        break;
    case DIALOGUE_BOX:
        m_Dialogue.side = (uint8_t)command->parameters[0].value;
        m_Dialogue.x = m_Dialogue.side == 0 ? 160 : 48;
        m_Dialogue.y = m_Dialogue.side == 0 ? 320 : 192;
        m_Dialogue.box = true;
        for (int16_t row = 0; row < 3; row++) {
            for (int16_t column = 0; column < 30; column++) {
                Text_PutGlyph(
                    m_Dialogue.x / 8 + column, m_Dialogue.y / 16 + row,
                    &m_Space, TEXT_WHITE);
            }
        }
        break;
    case DIALOGUE_TEXT:
        Text_PutText(
            m_Dialogue.x / 8, m_Dialogue.y / 16, &command->text, TEXT_WHITE);
        const uint8_t columns = Glyphs_Columns(&command->text);
        const int32_t x = m_Dialogue.x + columns * GLYPHS_COLUMN_WIDTH;
        m_Dialogue.x = Math16_Wrap(x);
        if (g_Input->actions == 0) {
            Wait_Delay(&m_Dialogue.wait, 2);
            m_Dialogue.phase = DIALOGUE_TEXT_WAIT;
        }
        break;
    case DIALOGUE_LINE:
        m_Dialogue.y = Math16_Wrap(m_Dialogue.y + 16);
        m_Dialogue.x = m_Dialogue.side == 0 ? 160 : 48;
        break;
    case DIALOGUE_TONE:
    case DIALOGUE_FACE:
    case DIALOGUE_SPRITE:
        Wait_Delay(&m_Dialogue.wait, 1);
        m_Dialogue.phase = DIALOGUE_COMMAND_WAIT;
        break;
    case DIALOGUE_BLACK_IN:
    case DIALOGUE_BLACK_OUT:
    case DIALOGUE_WHITE_IN:
    case DIALOGUE_WHITE_OUT:
        Fade_Begin(
            &m_Dialogue.fade,
            command->kind == DIALOGUE_BLACK_IN //
                ? PALETTE_FADE_FROM_BLACK
                : command->kind == DIALOGUE_BLACK_OUT //
                    ? PALETTE_FADE_TO_BLACK
                    : command->kind == DIALOGUE_WHITE_IN
                        ? PALETTE_FADE_FROM_WHITE
                        : PALETTE_FADE_TO_WHITE,
            m_Dialogue.values[0]);
        m_Dialogue.phase = DIALOGUE_FADING;
        break;
    case DIALOGUE_GAIJI:
        Text_PutGaiji(
            m_Dialogue.x / 8, m_Dialogue.y / 16, (uint8_t)m_Dialogue.values[0],
            TEXT_WHITE);
        m_Dialogue.x = Math16_Wrap(m_Dialogue.x + 16);
        break;
    case DIALOGUE_SHAKE:
        m_Dialogue.shake_step = 0;
        Video_ScrollUp(396);
        Wait_Delay(&m_Dialogue.wait, 1);
        m_Dialogue.phase = DIALOGUE_SHAKING;
        break;
    case DIALOGUE_KEY:
    case DIALOGUE_STOP_WAIT:
        m_Dialogue.timeout =
            command->kind == DIALOGUE_KEY ? m_Dialogue.values[0] : 0;
        m_Dialogue.elapsed = 0;
        M_Poll(sample, DIALOGUE_RELEASE);
        break;
    case DIALOGUE_MUSIC_LOAD: {
        MUSIC_ID song;
        MUST(Audio_FindSong(command->name, &song));
        Audio_LoadSong(song);
        Audio_StartSong();
        break;
    }
    case DIALOGUE_MUSIC_STOP:
        Audio_StopSong();
        break;
    case DIALOGUE_MUSIC_START:
        Audio_StartSong();
        break;
    case DIALOGUE_EFFECT: {
        Audio_ResetEffects();
        const uint8_t id = (uint8_t)m_Dialogue.values[0];
        if (id != UINT8_MAX) {
            FAIL_IF(
                Audio_AreEffectsOn() && id > 16,
                "Invalid dialogue sound effect");
            Audio_PlayEffect((AUDIO_EFFECT)id);
        }
        Audio_UpdateEffects();
        break;
    }
    case DIALOGUE_CLEAR_PATTERNS:
        Gameplay_ClearStagePatterns();
        break;
    case DIALOGUE_LOAD_PATTERNS:
        MUST(Gameplay_AppendPatterns(&command->bank->bank));
        break;
    case DIALOGUE_FREE_IMAGES:
        m_Dialogue.player_faces_bound = false;
        m_Dialogue.boss_faces_bound = false;
        break;
    case DIALOGUE_STOP:
        M_Stop();
        break;
    }
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (m_Dialogue.phase == DIALOGUE_FADING) {
            if (!Fade_Update(&m_Dialogue.fade)) {
                return OK;
            }
            m_Dialogue.phase = DIALOGUE_RUN;
        }
        if (!Wait_Ready(&m_Dialogue.wait)) {
            return OK;
        }
        memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
        switch (m_Dialogue.phase) {
        case DIALOGUE_PREPARE:
            m_Dialogue.player_faces_bound = true;
            Transition_ClearText();
            Palette_SetTone(100);
            Video_AccessPage(m_Dialogue.front_page);
            M_Boxes();
            return OK;
        case DIALOGUE_BOX_WAIT:
            m_Dialogue.box_tile++;
            if (m_Dialogue.box_tile < 3) {
                M_Boxes();
                return OK;
            }
            Video_AccessPage(m_Dialogue.back_page);
            Video_CopyRect(m_Dialogue.front_page, 32, 16, 384, 368, 32, 16);
            Video_AccessPage(m_Dialogue.front_page);
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_RUN:
            MUST(M_Command(sample));
            break;
        case DIALOGUE_COMMAND_WAIT:
            MUST(M_AfterCommand());
            break;
        case DIALOGUE_TEXT_WAIT:
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_RELEASE:
        case DIALOGUE_PRESS: {
            Input_Accumulate(sample);
            const bool pressed = g_Input->actions != 0;
            if (m_Dialogue.phase == DIALOGUE_RELEASE) {
                if (pressed) {
                    M_Poll(sample, DIALOGUE_RELEASE);
                    return OK;
                }
                if (m_Dialogue.timeout == 0) {
                    m_Dialogue.timeout = 9999;
                }
                if (m_Dialogue.timeout >= 0) {
                    M_Poll(sample, DIALOGUE_PRESS);
                    return OK;
                }
            } else if (!pressed) {
                if (m_Dialogue.timeout != 9999) {
                    m_Dialogue.elapsed++;
                }
                if (m_Dialogue.elapsed < m_Dialogue.timeout) {
                    M_Poll(sample, DIALOGUE_PRESS);
                    return OK;
                }
            }
            if (m_Dialogue.command->kind == DIALOGUE_STOP_WAIT) {
                M_Stop();
            } else {
                m_Dialogue.phase = DIALOGUE_RUN;
            }
            break;
        }
        case DIALOGUE_SHAKING:
            m_Dialogue.shake_step++;
            if (m_Dialogue.shake_step <= m_Dialogue.values[0]) {
                Video_ScrollUp((m_Dialogue.shake_step & 1) != 0 ? 4 : 396);
                Wait_Delay(&m_Dialogue.wait, 1);
                return OK;
            }
            Video_ScrollUp(0);
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_POST_WAIT:
            m_Dialogue.phase = DIALOGUE_DONE;
            return OK;
        case DIALOGUE_DONE:
            return OK;
        case DIALOGUE_IDLE:
        case DIALOGUE_FADING:
            return FAIL("Invalid dialogue phase");
        }
    }
}

void Dialogue_Begin(const DIALOGUE_ASSETS *const assets)
{
    ASSERT(m_Dialogue.assets == nullptr && assets->data != nullptr);
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
    m_Dialogue.assets = assets;
}

// Starts one dialogue call on the displayed page. Resumes the current script
// cursor when reused; replacing it discards that cursor. Retains text cursor,
// speaker, numeric default and Extra's byte exit counter across calls.
static void M_Start(const DIALOGUE_SCRIPT *const script)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    ASSERT(
        m_Dialogue.phase == DIALOGUE_IDLE || m_Dialogue.phase == DIALOGUE_DONE);
    ASSERT(script != nullptr);
    ASSERT(
        script == m_Dialogue.assets->stage[script->character][script->stage]
        || script == m_Dialogue.assets->bad[script->character]);
    if (m_Dialogue.script != script) {
        m_Dialogue.script = script;
        m_Dialogue.cursor = 0;
    }
    if (!m_Dialogue.faces_initialized
        || m_Dialogue.face_character != script->character
        || m_Dialogue.face_stage != script->stage) {
        m_Dialogue.face_character = script->character;
        m_Dialogue.face_stage = script->stage;
        m_Dialogue.boss_faces =
            &m_Dialogue.assets->data
                 ->faces[m_StageFaces[script->character][script->stage]];
        m_Dialogue.boss_faces_bound = true;
        m_Dialogue.faces_initialized = true;
    }
    m_Dialogue.front_page = g_Video->visible_page;
    m_Dialogue.back_page = m_Dialogue.front_page ^ 1;
    m_Dialogue.phase = DIALOGUE_PREPARE;
    m_Dialogue.box_tile = 0;
    m_Dialogue.box = false;
    memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
}

// Drains ready work through the next original wait or completion. Uses the
// shared live numeric default and exact reset/sense pairs. Retains completion
// until Start or End. Failure retains preceding effects and permits only End.
// Resolves absolute CDG aliases within loaded portrait bindings. Reports
// aliases to unrelated Gameplay CDGs as unsupported.
static RESULT M_Step(const INPUT_SAMPLE *const sample, bool *const complete)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    ASSERT(m_Dialogue.phase != DIALOGUE_IDLE);
    const RESULT result = M_Update(sample);
    m_Dialogue.failed = !IS_OK(result);
    *complete = m_Dialogue.phase == DIALOGUE_DONE;
    return result;
}

void Dialogue_End(void)
{
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
}

static void M_SceneUpdate(void)
{
    bool complete;
    const RESULT result = M_Step(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumeDialogue();
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    const DIALOGUE_ASSETS *const assets = &g_Assets->dialogue;
    M_Start(
        Scene_IsOpen(SCENE_DIALOGUE_BAD)
            ? assets->bad[session->character]
            : assets->stage[session->character][session->stage]);
    M_SceneUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneDialogue = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
};
