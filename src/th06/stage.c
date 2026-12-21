#include "th06/stage.h"

#include "th06/anm.h"
#include "th06/game_time.h"
#include "th06/gui.h"
#include "th06/playfield.h"
#include "th06/session.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/math/x87.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <string.h>

#define M_ANM_SLOT 4
#define M_FIRST_SPRITE 0x300
#define M_SPELL_CARD_SCRIPT 0x2b3
#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_DRAW2_PRIORITY 4
#define M_NAME_SIZE 0x80
#define M_OBJECTS_OFFSET 0x490
#define M_QUAD_SIZE 28
#define M_INSTANCE_SIZE 16
#define M_INSTR_SIZE 20

static STAGE m_Stage;
const STAGE *const g_Stage = &m_Stage;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static CHAIN_ELEM m_Draw2Elem;

static const char *const m_Paths[][2] = {
    { "dummy", "dummy" },
    { "data/stg1bg.anm", "data/stage1.std" },
    { "data/stg2bg.anm", "data/stage2.std" },
    { "data/stg3bg.anm", "data/stage3.std" },
    { "data/stg4bg.anm", "data/stage4.std" },
    { "data/stg5bg.anm", "data/stage5.std" },
    { "data/stg6bg.anm", "data/stage6.std" },
    { "data/stg7bg.anm", "data/stage7.std" },
};

static VEC3 M_ReadVec3(READER *const reader)
{
    const float x = Reader_ReadF32(reader);
    const float y = Reader_ReadF32(reader);
    const float z = Reader_ReadF32(reader);
    return (VEC3) { x, y, z };
}

static RESULT M_ReadName(READER *const reader, char **const out)
{
    char bytes[M_NAME_SIZE];
    Reader_ReadBytes(reader, bytes, sizeof(bytes));
    FAIL_IF(Reader_Failed(reader), "names run past the file");
    const char *const end = memchr(bytes, '\0', sizeof(bytes));
    const size_t length =
        end != nullptr ? (size_t)(end - bytes) : sizeof(bytes);
    return Cp932_DecodeText(bytes, length, out);
}

static RESULT M_ReadObject(
    READER *const reader, const size_t offset, STAGE_OBJECT *const object)
{
    Reader_Seek(reader, offset + 2);
    object->layer = Reader_ReadI8(reader);
    Reader_Skip(reader, 1);
    object->pos = M_ReadVec3(reader);
    object->size = M_ReadVec3(reader);
    const size_t quads = Reader_Tell(reader);
    while (true) {
        const int16_t type = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        FAIL_IF(Reader_Failed(reader), "a quad list runs past the file");
        if (type < 0) {
            break;
        }
        FAIL_IF(size < M_QUAD_SIZE, "a quad is %d bytes", size);
        Reader_Skip(reader, (size_t)size - 4);
        object->quad_count++;
    }
    object->quads =
        Mem_AllocArrZ((size_t)object->quad_count, sizeof(STAGE_QUAD));
    Reader_Seek(reader, quads);
    for (int32_t i = 0; i < object->quad_count; i++) {
        const size_t start = Reader_Tell(reader);
        STAGE_QUAD *const quad = &object->quads[i];
        quad->type = Reader_ReadI16(reader);
        const int16_t size = Reader_ReadI16(reader);
        quad->script = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        quad->pos = M_ReadVec3(reader);
        quad->width = Reader_ReadF32(reader);
        quad->height = Reader_ReadF32(reader);
        Reader_Seek(reader, start + (size_t)size);
    }
    return OK;
}

// Checks that the script stops on its last instruction and that every
// keyframe has a keyframe after it, which the camera moves towards.
static RESULT M_CheckScript(void)
{
    const STAGE_INSTR *const script = m_Stage.data.script;
    const int32_t count = m_Stage.data.script_count;
    FAIL_IF(count == 0, "the script is empty");
    const STAGE_INSTR *const last = &script[count - 1];
    FAIL_IF(
        last->opcode >= STAGE_OP_KEYFRAME && last->opcode <= STAGE_OP_WAIT
            && !(last->opcode == STAGE_OP_KEYFRAME && last->frame == -1),
        "the script runs past its end");
    bool keyframe_after = false;
    for (int32_t i = count - 1; i >= 0; i--) {
        if (script[i].opcode != STAGE_OP_KEYFRAME) {
            continue;
        }
        FAIL_IF(
            script[i].frame != -1 && !keyframe_after,
            "the keyframe at %d has none after it", script[i].frame);
        keyframe_after = true;
    }
    return OK;
}

static RESULT M_Parse(READER *const reader)
{
    const int32_t object_count = Reader_ReadI16(reader);
    Reader_Skip(reader, 2);
    const size_t instances = (size_t)Reader_ReadI32(reader);
    const size_t script = (size_t)Reader_ReadI32(reader);
    Reader_Skip(reader, 4);
    FAIL_IF(Reader_Failed(reader) || object_count < 0, "bad header");
    MUST(M_ReadName(reader, &m_Stage.data.name));
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        MUST(M_ReadName(reader, &m_Stage.data.song_names[i]));
    }
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        MUST(M_ReadName(reader, &m_Stage.data.song_paths[i]));
    }

    m_Stage.data.objects =
        Mem_AllocArrZ((size_t)object_count, sizeof(STAGE_OBJECT));
    m_Stage.data.object_count = object_count;
    for (int32_t i = 0; i < object_count; i++) {
        Reader_Seek(reader, M_OBJECTS_OFFSET + 4 * (size_t)i);
        const size_t offset = (size_t)Reader_ReadI32(reader);
        FAIL_IF(Reader_Failed(reader), "object %d runs past the file", i);
        MUST(
            M_ReadObject(reader, offset, &m_Stage.data.objects[i]), "object %d",
            i);
        m_Stage.data.sprite_count += m_Stage.data.objects[i].quad_count;
    }

    Reader_Seek(reader, instances);
    while (Reader_ReadI16(reader) >= 0) {
        Reader_Skip(reader, M_INSTANCE_SIZE - 2);
        m_Stage.data.instance_count++;
    }
    FAIL_IF(Reader_Failed(reader), "the instances run past the file");
    m_Stage.data.instances = Mem_AllocArrZ(
        (size_t)m_Stage.data.instance_count, sizeof(STAGE_INSTANCE));
    Reader_Seek(reader, instances);
    for (int32_t i = 0; i < m_Stage.data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &m_Stage.data.instances[i];
        instance->object = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instance->pos = M_ReadVec3(reader);
        FAIL_IF(
            instance->object >= object_count, "instance %d places object %d", i,
            instance->object);
    }

    FAIL_IF(script > Reader_Size(reader), "the script starts past the file");
    m_Stage.data.script_count =
        (int32_t)((Reader_Size(reader) - script) / M_INSTR_SIZE);
    m_Stage.data.script =
        Mem_AllocArrZ((size_t)m_Stage.data.script_count, sizeof(STAGE_INSTR));
    Reader_Seek(reader, script);
    for (int32_t i = 0; i < m_Stage.data.script_count; i++) {
        STAGE_INSTR *const instr = &m_Stage.data.script[i];
        instr->frame = Reader_ReadI32(reader);
        instr->opcode = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instr->args = M_ReadVec3(reader);
    }
    return M_CheckScript();
}

// Starts a VM for each quad, at its script, and points the quad at it.
static void M_StartSprites(void)
{
    m_Stage.data.sprites =
        Mem_AllocArrZ((size_t)m_Stage.data.sprite_count, sizeof(ANM_VM));
    int16_t count = 0;
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        STAGE_OBJECT *const object = &m_Stage.data.objects[i];
        object->animating = true;
        for (int32_t j = 0; j < object->quad_count; j++) {
            STAGE_QUAD *const quad = &object->quads[j];
            Anm_StartScriptAtOrigin(
                &m_Stage.data.sprites[count], quad->script + M_FIRST_SPRITE);
            quad->sprite = count++;
        }
    }
}

static RESULT M_Load(const char *const anm_path, const char *const data_path)
{
    MUST(Anm_Load(M_ANM_SLOT, anm_path, M_FIRST_SPRITE));
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), data_path, VFS_IN_MEMORY, &reader), "%s",
        data_path);
    const RESULT result = M_Parse(&reader);
    Reader_Close(&reader);
    MUST(result, "%s", data_path);
    M_StartSprites();
    return OK;
}

static void M_Release(void)
{
    Anm_Free(M_ANM_SLOT);
    Mem_Free(m_Stage.data.name);
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        Mem_Free(m_Stage.data.song_names[i]);
        Mem_Free(m_Stage.data.song_paths[i]);
    }
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        Mem_Free(m_Stage.data.objects[i].quads);
    }
    Mem_Free(m_Stage.data.objects);
    Mem_Free(m_Stage.data.instances);
    Mem_Free(m_Stage.data.script);
    Mem_Free(m_Stage.data.sprites);
    m_Stage.data = (typeof(m_Stage.data)) {};
}

static void M_StepObjects(void)
{
    for (int32_t i = 0; i < m_Stage.data.object_count; i++) {
        STAGE_OBJECT *const object = &m_Stage.data.objects[i];
        if (!object->animating) {
            continue;
        }
        int32_t busy = 0;
        for (int32_t j = 0; j < object->quad_count; j++) {
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &m_Stage.data.sprites[quad->sprite];
            if (quad->type == 0 || quad->type == 1) {
                Anm_Step(vm);
            }
            if (vm->script != nullptr && vm->pc >= 0) {
                busy++;
            }
        }
        if (busy == 0) {
            object->animating = false;
        }
    }
}

static GFX_FOG M_GetFog(const float begin, const float end)
{
    const uint32_t color = m_Stage.fog.current.color;
    return (GFX_FOG) {
        .enabled = true,
        .mode = GFX_FOG_PER_PIXEL,
        .begin = begin,
        .end = end,
        .color = {
            (uint8_t)(color >> 16),
            (uint8_t)(color >> 8),
            (uint8_t)color,
            (uint8_t)(color >> 24),
        },
    };
}

static void M_PushFog(void)
{
    Playfield_SetFog(M_GetFog(1000.0f, 2000.0f));
}

// Runs the script instructions due at the current frame. Returns the one
// it stopped at, or the next keyframe after one it passed, as the
// original does: the camera and the clock look at that one.
static const STAGE_INSTR *M_RunScript(void)
{
    while (true) {
        const STAGE_INSTR *const instr =
            &m_Stage.data.script[m_Stage.script.index];
        const bool due = m_Stage.script.time.current >= instr->frame;
        switch (instr->opcode) {
        case STAGE_OP_KEYFRAME:
            if (instr->frame == -1) {
                m_Stage.camera.key_pos = instr->args;
                m_Stage.camera.pos = m_Stage.camera.key_pos;
            } else if (due) {
                m_Stage.camera.pos = instr->args;
                m_Stage.camera.key_pos = instr->args;
                m_Stage.camera.key_frame = instr->frame;
                m_Stage.script.index++;
                const STAGE_INSTR *next = instr + 1;
                while (next->opcode != STAGE_OP_KEYFRAME) {
                    next++;
                }
                m_Stage.camera.next_key_frame = next->frame;
                m_Stage.camera.next_key_pos = next->args;
                return next;
            }
            return instr;
        case STAGE_OP_FOG:
            if (!due) {
                return instr;
            }
            memcpy(&m_Stage.fog.current.color, &instr->args.x, 4);
            m_Stage.fog.current.near = instr->args.y;
            m_Stage.fog.current.far = instr->args.z;
            M_PushFog();
            m_Stage.script.index++;
            m_Stage.fog.to = m_Stage.fog.current;
            continue;
        case STAGE_OP_FOG_FADE:
            if (!due) {
                return instr;
            }
            m_Stage.fog.from = m_Stage.fog.current;
            memcpy(&m_Stage.fog.frames, &instr->args.x, 4);
            Timer_Set(&m_Stage.fog.time, 0);
            m_Stage.script.index++;
            continue;
        case STAGE_OP_CAMERA_OFFSET:
            if (!due) {
                return instr;
            }
            m_Stage.offset.from = m_Stage.offset.to;
            m_Stage.offset.to = instr->args;
            m_Stage.script.index++;
            continue;
        case STAGE_OP_OFFSET_FADE:
            if (!due) {
                return instr;
            }
            memcpy(&m_Stage.offset.frames, &instr->args.x, 4);
            Timer_Set(&m_Stage.offset.time, 0);
            m_Stage.script.index++;
            continue;
        case STAGE_OP_WAIT:
            if (!m_Stage.script.resume) {
                return instr;
            }
            m_Stage.script.index++;
            m_Stage.script.resume = false;
            continue;
        default:
            return instr;
        }
    }
}

static void M_FadeOffset(void)
{
    if (m_Stage.offset.time.current < m_Stage.offset.frames) {
        Timer_Tick(&m_Stage.offset.time);
    } else {
        Timer_Set(&m_Stage.offset.time, m_Stage.offset.frames);
    }
    const VEC3 delta = Vec3_Sub(m_Stage.offset.to, m_Stage.offset.from);
    const float t =
        (float)m_Stage.offset.time.current / (float)m_Stage.offset.frames;
    Playfield_SetCameraOffset((VEC3) {
        delta.x * t + m_Stage.offset.from.x,
        delta.y * t + m_Stage.offset.from.y,
        delta.z * t + m_Stage.offset.from.z,
    });
}

static void M_FadeFog(void)
{
    Timer_Tick(&m_Stage.fog.time);
    float t = (float)m_Stage.fog.time.current / (float)m_Stage.fog.frames;
    if (t >= 1.0f) {
        t = 1.0f;
    }
    const STAGE_FOG *const from = &m_Stage.fog.from;
    const STAGE_FOG *const to = &m_Stage.fog.to;
    uint32_t color = 0;
    for (int32_t i = 0; i < 4; i++) {
        const float a = (float)((from->color >> (i * 8)) & 0xff);
        const float b = (float)((to->color >> (i * 8)) & 0xff);
        color |= (uint32_t)(uint8_t)X87_Ftol((b - a) * t + a) << (i * 8);
    }
    m_Stage.fog.current.color = color;
    m_Stage.fog.current.near = (to->near - from->near) * t + from->near;
    m_Stage.fog.current.far = (to->far - from->far) * t + from->far;
    M_PushFog();
    if (m_Stage.fog.time.current >= m_Stage.fog.frames) {
        m_Stage.fog.frames = 0;
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Stage.data.script == nullptr) {
        return CHAIN_CONTINUE;
    }
    if (GameTime_IsFrozen()) {
        m_Stage.spell_card.background.color =
            COLOR_ARGB(0x60, 0x80, 0x30, 0x30);
        return CHAIN_CONTINUE;
    }
    const STAGE_INSTR *const instr = M_RunScript();
    if (instr->frame != -1) {
        const float elapsed = (float)m_Stage.script.time.current
            - (float)m_Stage.camera.key_frame;
        const float t = elapsed
            / (float)(m_Stage.camera.next_key_frame - m_Stage.camera.key_frame);
        const VEC3 next = m_Stage.camera.next_key_pos;
        const VEC3 key = m_Stage.camera.key_pos;
        m_Stage.camera.pos.x = (next.x - key.x) * t + key.x;
        m_Stage.camera.pos.y = (next.y - key.y) * t + key.y;
        m_Stage.camera.pos.z = (next.z - key.z) * t + key.z;
    }
    if (m_Stage.offset.frames != 0) {
        M_FadeOffset();
    }
    if (m_Stage.fog.frames != 0) {
        M_FadeFog();
    }
    if (instr->opcode != STAGE_OP_WAIT) {
        Timer_Tick(&m_Stage.script.time);
    }
    M_StepObjects();
    if (m_Stage.spell_card.state >= 1) {
        if (m_Stage.spell_card.frames == 60) {
            m_Stage.spell_card.state++;
        }
        m_Stage.spell_card.frames++;
        Anm_Step(&m_Stage.spell_card.background);
    }
    return CHAIN_CONTINUE;
}

static bool M_ProjectVisible(
    const MAT4 *const matrix, const ANM_DRAW *const draw)
{
    const VEC3 projected = Mat4_Project(
        (VEC3) {}, &draw->view.viewport, &draw->view.projection,
        &draw->view.view, matrix);
    return projected.y >= draw->view.viewport.y
        && projected.y <= draw->view.viewport.y + draw->view.viewport.height;
}

static bool M_ObjectVisible(
    const STAGE_OBJECT *const object, const STAGE_INSTANCE *const instance,
    const ANM_DRAW *const draw)
{
    MAT4 matrix = Mat4_Identity();
    for (int32_t side = 0; side < 2; side++) {
        matrix.m[3][0] = object->pos.x + instance->pos.x - m_Stage.camera.pos.x;
        if (side != 0) {
            matrix.m[3][0] += object->size.x;
        }
        matrix.m[3][1] =
            -(object->pos.y + instance->pos.y - m_Stage.camera.pos.y);
        matrix.m[3][2] = object->pos.z + instance->pos.z - m_Stage.camera.pos.z
            + object->size.z;
        if (M_ProjectVisible(&matrix, draw)) {
            return true;
        }
        matrix.m[3][1] -= object->size.y;
        if (M_ProjectVisible(&matrix, draw)) {
            return true;
        }
        matrix.m[3][2] -= object->size.z;
        if (M_ProjectVisible(&matrix, draw)) {
            return true;
        }
        matrix.m[3][1] += object->size.y;
        if (M_ProjectVisible(&matrix, draw)) {
            return true;
        }
    }
    return false;
}

static void M_DrawLayer(const int32_t layer)
{
    ANM_DRAW draw = Playfield_GetDraw();
    draw.interpolate = true;
    draw.view.fog = M_GetFog(m_Stage.fog.current.near, m_Stage.fog.current.far);
    draw.view.id = ANM_VIEW_STAGE;
    for (int32_t i = 0; i < m_Stage.data.instance_count; i++) {
        const STAGE_INSTANCE *const instance = &m_Stage.data.instances[i];
        const STAGE_OBJECT *const object =
            &m_Stage.data.objects[instance->object];
        if (object->layer != layer
            || !M_ObjectVisible(object, instance, &draw)) {
            continue;
        }
        for (int32_t j = 0; j < object->quad_count; j++) {
            draw.part = (uint32_t)i << 16 | (uint32_t)j;
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &m_Stage.data.sprites[quad->sprite];
            if (quad->type != 0 || vm->sprite_data == nullptr) {
                continue;
            }
            vm->pos = (VEC3) {
                quad->pos.x + instance->pos.x - m_Stage.camera.pos.x,
                quad->pos.y + instance->pos.y - m_Stage.camera.pos.y,
                quad->pos.z + instance->pos.z - m_Stage.camera.pos.z,
            };
            if (quad->width != 0.0f) {
                vm->scale_x = quad->width / vm->sprite_data->width;
            }
            if (quad->height != 0.0f) {
                vm->scale_y = quad->height / vm->sprite_data->height;
            }
            if (vm->auto_rotate == 2) {
                const float width =
                    quad->width != 0.0f ? quad->width : vm->sprite_data->width;
                MAT4 matrix = Mat4_Identity();
                matrix.m[3][0] = vm->pos.x;
                matrix.m[3][1] = -vm->pos.y;
                matrix.m[3][2] = vm->pos.z;
                const VEC3 origin = Mat4_Project(
                    (VEC3) {}, &draw.view.viewport, &draw.view.projection,
                    &draw.view.view, &matrix);
                matrix.m[3][0] += width * vm->scale_x;
                const VEC3 right = Mat4_Project(
                    (VEC3) {}, &draw.view.viewport, &draw.view.projection,
                    &draw.view.view, &matrix);
                vm->scale_x = (right.x - origin.x) / width;
                vm->scale_y = vm->scale_x;
                vm->pos = origin;
                // DXVK maps a pre-transformed depth through the viewport's
                // depth range too, which puts these behind the floor.
                ANM_DRAW screen = Playfield_GetScreenDraw();
                screen.interpolate = true;
                screen.part = draw.part;
                Anm_DrawNoRound(vm, &screen);
            } else {
                Anm_Draw3D(vm, &draw);
            }
        }
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    m_Stage.fog.color_changed = false;
    if (m_Stage.spell_card.state <= 1 && !Gui_IsLoadingShown()) {
        M_DrawLayer(0);
        M_DrawLayer(1);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    if (m_Stage.spell_card.state <= 1 && !Gui_IsLoadingShown()) {
        M_DrawLayer(2);
        M_DrawLayer(3);
        if (m_Stage.spell_card.state == 1) {
            const GFX_VIEW view =
                Anm_GetScreenView(g_Playfield->viewport, ANM_VIEW_PLAY_AREA);
            const uint8_t alpha =
                (uint8_t)(m_Stage.spell_card.frames * 255 / 60);
            Anm_DrawRectIn(
                &view, (GFX_RECT) { 32, 16, 384, 448 }, (uint32_t)alpha << 24);
        }
    }
    if (m_Stage.spell_card.state >= 1) {
        if (m_Stage.spell_card.frames <= 0) {
            Anm_StartScript(
                &m_Stage.spell_card.background, M_SPELL_CARD_SCRIPT);
        }
        ANM_DRAW screen = Playfield_GetScreenDraw();
        screen.interpolate = true;
        Anm_Draw(&m_Stage.spell_card.background, &screen);
    }
    Playfield_SetFixedCamera();
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    Gfx_CutViews();
    const int32_t stage = g_Session->run.stage;
    FAIL_IF(stage < 0 || stage > STAGE_EXTRA, "no stage %d", stage);
    Timer_Set(&m_Stage.script.time, 0);
    m_Stage.script.index = 0;
    m_Stage.camera.pos = (VEC3) {};
    m_Stage.spell_card.state = 0;
    m_Stage.fog.frames = 0;
    const RESULT result = M_Load(m_Paths[stage][0], m_Paths[stage][1]);
    if (!IS_OK(result)) {
        M_Release();
        return result;
    }
    m_Stage.fog.current = (STAGE_FOG) {
        .near = 200.0f,
        .far = 500.0f,
        .color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00),
    };
    M_PushFog();
    m_Stage.offset.to = (VEC3) { 0.0f, 0.0f, 1.0f };
    m_Stage.offset.from = (VEC3) { 0.0f, 0.0f, 1.0f };
    m_Stage.offset.frames = 1;
    Timer_Set(&m_Stage.offset.time, 0);
    m_Stage.script.resume = false;
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_Release();
}

RESULT Stage_Register(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
    M_PushFog();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    Chain_InitElem(&m_Draw2Elem, M_Draw2, nullptr);
    return Chain_AddDraw(&m_Draw2Elem, M_DRAW2_PRIORITY);
}

void Stage_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Chain_Remove(&m_Draw2Elem);
}

void Stage_StartSpellCard(void)
{
    m_Stage.spell_card.state = 1;
    m_Stage.spell_card.frames = 0;
}

void Stage_EndSpellCard(void)
{
    m_Stage.spell_card.state = 0;
}

void Stage_Resume(void)
{
    m_Stage.script.resume = true;
}
