#include "th09/stage.h"

#include "th09/anm.h"
#include "th09/game_time.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/host.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "core/vfs.h"
#include "stg/chain.h"
#include "stg/sse.h"

#include <string.h>

// The world files' sprites and scripts are numbered from here.
#define M_FIRST_SPRITE 0x400
#define M_CALC_PRIORITY 8
#define M_DRAW_PRIORITY 6
#define M_DRAW2_PRIORITY 8
#define M_NAME_SIZE 0x80
#define M_OBJECTS_OFFSET 0x490
#define M_QUAD_SIZE 28
#define M_LINE_QUAD_SIZE 36
#define M_INSTANCE_SIZE 16
#define M_INSTR_SIZE 20
#define M_FOV MATH_PI_RATIO(1, 6)
#define M_FIXED_FOV MATH_PI_RATIO(1, 10)
#define M_FROZEN_TINT COLOR_ARGB(0x40, 0x30, 0x30, 0x30)
#define M_NO_TINT COLOR_ARGB(0x00, 0x80, 0x80, 0x80)

// A side's chain elements and the fog that its first draw sets up for all
// four layers.
typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM draw2;
    GFX_FOG fog;
} M_ELEMS;

static STAGE m_Stages[SIDE_SHARED];

const STAGE *const g_Stages = m_Stages;

static M_ELEMS m_Elems[SIDE_SHARED];
// The colors that the last line quad gave its 4 vertices. The original
// builds each line quad in the same vertices on its stack, and a pair past
// the fog's far plane only clears its alpha, keeping the colors before.
static uint32_t m_LineColors[4];
// What the original's line vertices hold when a side's first stage draw
// starts: left on its stack by an earlier call. Its second starts with
// zeros.
static const uint32_t m_FirstLineColors[4] = { 0x10, 0x1, 0xf81203, 0x800000 };

// The layers' depth test, shared by both sides: P2's layers 2 and 3 draw
// after P1's second draw has turned it off.
static GFX_DEPTH_TEST m_DepthTest = GFX_DEPTH_ALWAYS;
// The ANM file in ANM_SLOT_STAGE, which the second side finds loaded.
static const char *m_AnmPath;

// The ANM and data files of each stage.
static const char *const m_Paths[][2] = {
    { "world01.anm", "world01.std" },  { "world00.anm", "world00.std" },
    { "world03.anm", "world03.std" },  { "world04.anm", "world04.std" },
    { "world05.anm", "world05.std" },  { "world06.anm", "world06.std" },
    { "world07.anm", "world07.std" },  { "world01.anm", "world01.std" },
    { "world09.anm", "world09.std" },  { "world10.anm", "world10.std" },
    { "world11.anm", "world11.std" },  { "world12.anm", "world12.std" },
    { "world13.anm", "world13.std" },  { "world09.anm", "world09m.std" },
    { "world11.anm", "world11m.std" }, { "world13.anm", "world13m.std" },
};

static SIDE_ID M_Side(const STAGE *const stage)
{
    return (SIDE_ID)(stage - m_Stages);
}

static VEC3 M_ReadVec3(READER *const reader)
{
    const float x = Reader_ReadF32(reader);
    const float y = Reader_ReadF32(reader);
    const float z = Reader_ReadF32(reader);
    return (VEC3) { x, y, z };
}

static int32_t M_Bits(const float value)
{
    int32_t bits;
    memcpy(&bits, &value, 4);
    return bits;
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
        const int16_t least =
            type == STAGE_QUAD_LINE ? M_LINE_QUAD_SIZE : M_QUAD_SIZE;
        FAIL_IF(size < least, "a quad of type %d is %d bytes", type, size);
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
        if (quad->type == STAGE_QUAD_LINE) {
            quad->end = M_ReadVec3(reader);
            quad->width = Reader_ReadF32(reader);
        } else {
            quad->width = Reader_ReadF32(reader);
            quad->height = Reader_ReadF32(reader);
        }
        Reader_Seek(reader, start + (size_t)size);
    }
    return OK;
}

// Checks that the script stops on its last instruction and that every jump
// lands in it.
static RESULT M_CheckScript(const STAGE *const stage)
{
    const STAGE_INSTR *const script = stage->data.script;
    const int32_t count = stage->data.script_count;
    FAIL_IF(count == 0, "the script is empty");
    const STAGE_INSTR *const last = &script[count - 1];
    FAIL_IF(
        last->frame != -1 && last->opcode != STAGE_OP_JUMP,
        "the script runs past its end");
    for (int32_t i = 0; i < count; i++) {
        const STAGE_INSTR *const instr = &script[i];
        if (instr->opcode == STAGE_OP_JUMP && instr->frame != -1) {
            const int32_t target = M_Bits(instr->args.x);
            FAIL_IF(
                target < 0 || target >= count, "a jump at %d goes to %d", i,
                target);
        }
    }
    return OK;
}

static RESULT M_Parse(STAGE *const stage, READER *const reader)
{
    const int32_t object_count = Reader_ReadI16(reader);
    Reader_Skip(reader, 2);
    const size_t instances = (size_t)Reader_ReadI32(reader);
    const size_t script = (size_t)Reader_ReadI32(reader);
    Reader_Skip(reader, 4);
    FAIL_IF(Reader_Failed(reader) || object_count < 0, "bad header");
    MUST(M_ReadName(reader, &stage->data.name));
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        MUST(M_ReadName(reader, &stage->data.song_names[i]));
    }
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        MUST(M_ReadName(reader, &stage->data.song_paths[i]));
    }

    stage->data.objects =
        Mem_AllocArrZ((size_t)object_count, sizeof(STAGE_OBJECT));
    stage->data.object_count = object_count;
    for (int32_t i = 0; i < object_count; i++) {
        Reader_Seek(reader, M_OBJECTS_OFFSET + 4 * (size_t)i);
        const size_t offset = (size_t)Reader_ReadI32(reader);
        FAIL_IF(Reader_Failed(reader), "object %d runs past the file", i);
        MUST(
            M_ReadObject(reader, offset, &stage->data.objects[i]), "object %d",
            i);
        stage->data.sprite_count += stage->data.objects[i].quad_count;
    }

    Reader_Seek(reader, instances);
    while (Reader_ReadI16(reader) >= 0) {
        Reader_Skip(reader, M_INSTANCE_SIZE - 2);
        stage->data.instance_count++;
    }
    FAIL_IF(Reader_Failed(reader), "the instances run past the file");
    stage->data.instances = Mem_AllocArrZ(
        (size_t)stage->data.instance_count, sizeof(STAGE_INSTANCE));
    Reader_Seek(reader, instances);
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        STAGE_INSTANCE *const instance = &stage->data.instances[i];
        instance->object = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instance->pos = M_ReadVec3(reader);
        FAIL_IF(
            instance->object >= object_count, "instance %d places object %d", i,
            instance->object);
    }

    FAIL_IF(script > Reader_Size(reader), "the script starts past the file");
    stage->data.script_count =
        (int32_t)((Reader_Size(reader) - script) / M_INSTR_SIZE);
    stage->data.script =
        Mem_AllocArrZ((size_t)stage->data.script_count, sizeof(STAGE_INSTR));
    Reader_Seek(reader, script);
    for (int32_t i = 0; i < stage->data.script_count; i++) {
        STAGE_INSTR *const instr = &stage->data.script[i];
        instr->frame = Reader_ReadI32(reader);
        instr->opcode = Reader_ReadI16(reader);
        Reader_Skip(reader, 2);
        instr->args = M_ReadVec3(reader);
    }
    return M_CheckScript(stage);
}

// Starts a VM for each quad, at its script, and points the quad at it.
static void M_StartSprites(STAGE *const stage)
{
    stage->data.sprites =
        Mem_AllocArrZ((size_t)stage->data.sprite_count, sizeof(ANM_VM));
    int16_t count = 0;
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        STAGE_OBJECT *const object = &stage->data.objects[i];
        object->animating = true;
        for (int32_t j = 0; j < object->quad_count; j++) {
            STAGE_QUAD *const quad = &object->quads[j];
            Anm_StartScriptAtOrigin(
                &stage->data.sprites[count], quad->script + M_FIRST_SPRITE);
            quad->sprite = count++;
        }
    }
}

// Loads the ANM file of index, unless the other side has, and the data
// file.
static RESULT M_Load(STAGE *const stage, const int32_t index)
{
    const char *const anm_path = m_Paths[index][0];
    if (m_AnmPath == nullptr || strcmp(m_AnmPath, anm_path) != 0) {
        m_AnmPath = nullptr;
        MUST(Anm_Load(ANM_SLOT_STAGE, anm_path, M_FIRST_SPRITE));
        m_AnmPath = anm_path;
    }
    const char *const path = m_Paths[index][1];
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = M_Parse(stage, &reader);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    M_StartSprites(stage);
    return OK;
}

// Releases the data and the shared ANM file, which the other side's
// release finds gone.
static void M_Release(STAGE *const stage)
{
    Anm_Free(ANM_SLOT_STAGE);
    m_AnmPath = nullptr;
    Mem_Free(stage->data.name);
    for (int32_t i = 0; i < STAGE_SONG_COUNT; i++) {
        Mem_Free(stage->data.song_names[i]);
        Mem_Free(stage->data.song_paths[i]);
    }
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        Mem_Free(stage->data.objects[i].quads);
    }
    Mem_Free(stage->data.objects);
    Mem_Free(stage->data.instances);
    Mem_Free(stage->data.script);
    Mem_Free(stage->data.sprites);
    stage->data = (typeof(stage->data)) {};
}

static void M_StepObjects(STAGE *const stage)
{
    for (int32_t i = 0; i < stage->data.object_count; i++) {
        STAGE_OBJECT *const object = &stage->data.objects[i];
        if (!object->animating) {
            continue;
        }
        int32_t busy = 0;
        for (int32_t j = 0; j < object->quad_count; j++) {
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &stage->data.sprites[quad->sprite];
            if (quad->type == STAGE_QUAD_SPRITE
                || quad->type == STAGE_QUAD_LINE) {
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

// Restarts the script after the label that script.label names. A label
// the script lacks stays set, so that the next wait passes.
static void M_GoToLabel(STAGE *const stage)
{
    for (int32_t i = 0; i < stage->data.script_count; i++) {
        const STAGE_INSTR *const instr = &stage->data.script[i];
        if (instr->frame == -1) {
            return;
        }
        if (instr->opcode == STAGE_OP_LABEL
            && M_Bits(instr->args.x) == stage->script.label) {
            stage->script.index = i + 1;
            Timer_Set(&stage->script.time, instr->frame);
            stage->script.label = 0;
            return;
        }
    }
}

static void M_StartFade(
    STAGE *const stage, const STAGE_FADE fade, const STAGE_INSTR *const instr,
    const STAGE_EASE ease)
{
    stage->camera.frames[fade] = M_Bits(instr->args.x);
    Timer_Set(&stage->camera.time[fade], 0);
    stage->camera.ease[fade] = ease;
}

// Starts layer at the script of instr, or hides layer hidden for a negative
// script.
static void M_StartLayer(
    STAGE *const stage, const int32_t layer, const int32_t hidden,
    const STAGE_INSTR *const instr)
{
    const int32_t script = M_Bits(instr->args.x);
    if (script >= 0) {
        Anm_StartScriptAtOrigin(&stage->layers[layer], script + M_FIRST_SPRITE);
    } else {
        stage->layers[hidden].sprite = -1;
    }
}

// Runs the instruction at script.index, which is due. Returns false for a
// wait that holds.
static bool M_RunInstr(STAGE *const stage, const STAGE_INSTR *const instr)
{
    STAGE_CAMERA *const current = &stage->camera.current;
    STAGE_CAMERA *const end = &stage->camera.end;
    STAGE_CAMERA *const start = &stage->camera.start;
    STAGE_CAMERA *const start_tangent = &stage->camera.start_tangent;
    STAGE_CAMERA *const end_tangent = &stage->camera.end_tangent;
    const int32_t *const frames = stage->camera.frames;
    const STAGE_EASE ease = (STAGE_EASE)M_Bits(instr->args.y);
    switch (instr->opcode) {
    case STAGE_OP_KEYFRAME:
        stage->camera.pos = instr->args;
        stage->camera.key_pos = instr->args;
        stage->camera.key_frame = instr->frame;
        stage->camera.next_key_frame = instr[1].frame;
        stage->camera.next_key_pos = instr[1].args;
        break;
    case STAGE_OP_FOG:
        memcpy(&stage->fog.current.color, &instr->args.x, 4);
        stage->fog.current.near = instr->args.y;
        stage->fog.current.far = instr->args.z;
        stage->fog.to = stage->fog.current;
        break;
    case STAGE_OP_FOG_FADE:
        stage->fog.from = stage->fog.current;
        stage->fog.frames = M_Bits(instr->args.x);
        Timer_Set(&stage->fog.time, 0);
        break;
    case STAGE_OP_WAIT:
        if (stage->script.label == 0) {
            return false;
        }
        stage->script.label = 0;
        break;
    case STAGE_OP_EYE:
        start->eye = end->eye;
        end->eye = instr->args;
        if (frames[STAGE_FADE_EYE] == 0) {
            current->eye = instr->args;
        }
        break;
    case STAGE_OP_EYE_FADE:
        M_StartFade(stage, STAGE_FADE_EYE, instr, ease);
        break;
    case STAGE_OP_AT:
        start->at = end->at;
        end->at = instr->args;
        if (frames[STAGE_FADE_AT] == 0) {
            current->at = instr->args;
        }
        break;
    case STAGE_OP_AT_FADE:
        M_StartFade(stage, STAGE_FADE_AT, instr, ease);
        break;
    case STAGE_OP_UP:
        start->up = end->up;
        end->up = instr->args;
        if (frames[STAGE_FADE_UP] == 0) {
            current->up = instr->args;
        }
        break;
    case STAGE_OP_UP_FADE:
        M_StartFade(stage, STAGE_FADE_UP, instr, ease);
        break;
    case STAGE_OP_FOV:
        start->fov = end->fov;
        end->fov = instr->args.x;
        if (frames[STAGE_FADE_FOV] == 0) {
            current->fov = instr->args.x;
        }
        break;
    case STAGE_OP_FOV_FADE:
        M_StartFade(stage, STAGE_FADE_FOV, instr, ease);
        break;
    case STAGE_OP_CLEAR_COLOR:
        memcpy(&stage->clear_color, &instr->args.x, 4);
        break;
    case STAGE_OP_EYE_START:
        start->eye = instr->args;
        break;
    case STAGE_OP_EYE_END:
        end->eye = instr->args;
        break;
    case STAGE_OP_EYE_START_TANGENT:
        start_tangent->eye = instr->args;
        break;
    case STAGE_OP_EYE_END_TANGENT:
        end_tangent->eye = instr->args;
        break;
    case STAGE_OP_EYE_HERMITE:
        M_StartFade(stage, STAGE_FADE_EYE, instr, STAGE_EASE_HERMITE);
        break;
    case STAGE_OP_AT_START:
        start->at = instr->args;
        break;
    case STAGE_OP_AT_END:
        end->at = instr->args;
        break;
    case STAGE_OP_AT_START_TANGENT:
        start_tangent->at = instr->args;
        break;
    case STAGE_OP_AT_END_TANGENT:
        end_tangent->at = instr->args;
        break;
    case STAGE_OP_AT_HERMITE:
        M_StartFade(stage, STAGE_FADE_AT, instr, STAGE_EASE_HERMITE);
        break;
    case STAGE_OP_UP_START:
        start->up = instr->args;
        break;
    case STAGE_OP_UP_END:
        end->up = instr->args;
        break;
    case STAGE_OP_UP_START_TANGENT:
        start_tangent->up = instr->args;
        break;
    case STAGE_OP_UP_END_TANGENT:
        end_tangent->up = instr->args;
        break;
    case STAGE_OP_UP_HERMITE:
        M_StartFade(stage, STAGE_FADE_UP, instr, STAGE_EASE_HERMITE);
        break;
    case STAGE_OP_LAYER0:
        M_StartLayer(stage, 0, 0, instr);
        break;
    case STAGE_OP_LAYER1:
        // Retail hides layer 0 here too.
        M_StartLayer(stage, 1, 0, instr);
        break;
    case STAGE_OP_CAMERA_OFFSET:
        current->offset = instr->args;
        break;
    case STAGE_OP_SHAKE:
        stage->camera.shake.mode = (uint8_t)M_Bits(instr->args.x);
        Timer_Set(&stage->camera.shake.time, 0);
        break;
    case STAGE_OP_LAYER2:
        M_StartLayer(stage, 2, 2, instr);
        break;
    default:
        break;
    }
    return true;
}

// Runs the instructions due at the current frame, up to a jump. Returns
// the one it stopped at: the clock holds while that one is a wait, due or
// not.
static const STAGE_INSTR *M_RunScript(STAGE *const stage)
{
    while (true) {
        const STAGE_INSTR *const instr =
            &stage->data.script[stage->script.index];
        if (stage->script.time.current < instr->frame || instr->frame == -1) {
            return instr;
        }
        if (instr->opcode == STAGE_OP_JUMP) {
            stage->script.index = M_Bits(instr->args.x);
            Timer_Set(&stage->script.time, M_Bits(instr->args.y));
            stage->camera.frames[STAGE_FADE_EYE] = 0;
            return &stage->data.script[stage->script.index];
        }
        if (!M_RunInstr(stage, instr)) {
            return instr;
        }
        stage->script.index++;
    }
}

// Advances fade on its timer and returns its eased fraction. The fade
// ends on the update after its timer reaches its frames.
static float M_FadeFraction(STAGE *const stage, const STAGE_FADE fade)
{
    TIMER *const time = &stage->camera.time[fade];
    int32_t *const frames = &stage->camera.frames[fade];
    float t;
    if (time->current < *frames) {
        Timer_TickAt(time, GameTime_GetSpeed());
        t = Timer_GetFloat(time) / (float)*frames;
    } else {
        Timer_Set(time, *frames);
        t = 1.0f;
        *frames = 0;
    }
    float u;
    switch (stage->camera.ease[fade]) {
    case STAGE_EASE_OUT2:
        u = 1.0f - t;
        t = 1.0f - u * u;
        break;
    case STAGE_EASE_OUT3:
        u = 1.0f - t;
        t = 1.0f - u * u * u;
        break;
    case STAGE_EASE_OUT4:
        u = 1.0f - t;
        t = 1.0f - u * u * u * u;
        break;
    case STAGE_EASE_IN2:
        t = t * t;
        break;
    case STAGE_EASE_IN3:
        t = t * t * t;
        break;
    case STAGE_EASE_IN4:
        t = t * t * t * t;
        break;
    default:
        break;
    }
    return t;
}

static float M_Hermite(
    const float p0, const float p1, const float m0, const float m1,
    const float t)
{
    // The products round in the order that the original multiplies them.
    const float f00 = (2.0f * t + 1.0f) * (t - 1.0f) * (t - 1.0f);
    const float f01 = (3.0f - 2.0f * t) * t * t;
    const float f10 = (1.0f - t) * (1.0f - t) * t;
    const float f11 = (t - 1.0f) * t * t;
    return f00 * p0 + f01 * p1 + f10 * m0 + f11 * m1;
}

static VEC3 M_FadeVec3(
    STAGE *const stage, const STAGE_FADE fade, const VEC3 start, const VEC3 end,
    const VEC3 m0, const VEC3 m1)
{
    const float t = M_FadeFraction(stage, fade);
    if (stage->camera.ease[fade] != STAGE_EASE_HERMITE) {
        return (VEC3) {
            t * (end.x - start.x) + start.x,
            t * (end.y - start.y) + start.y,
            t * (end.z - start.z) + start.z,
        };
    }
    return (VEC3) {
        M_Hermite(start.x, end.x, m0.x, m1.x, t),
        M_Hermite(start.y, end.y, m0.y, m1.y, t),
        M_Hermite(start.z, end.z, m0.z, m1.z, t),
    };
}

static void M_FadeCamera(STAGE *const stage)
{
    STAGE_CAMERA *const current = &stage->camera.current;
    const STAGE_CAMERA *const start = &stage->camera.start;
    const STAGE_CAMERA *const end = &stage->camera.end;
    const STAGE_CAMERA *const m0 = &stage->camera.start_tangent;
    const STAGE_CAMERA *const m1 = &stage->camera.end_tangent;
    if (stage->camera.frames[STAGE_FADE_EYE] != 0) {
        current->eye = M_FadeVec3(
            stage, STAGE_FADE_EYE, start->eye, end->eye, m0->eye, m1->eye);
    }
    if (stage->camera.frames[STAGE_FADE_AT] != 0) {
        current->at = M_FadeVec3(
            stage, STAGE_FADE_AT, start->at, end->at, m0->at, m1->at);
    }
    if (stage->camera.frames[STAGE_FADE_UP] != 0) {
        current->up = M_FadeVec3(
            stage, STAGE_FADE_UP, start->up, end->up, m0->up, m1->up);
    }
    if (stage->camera.frames[STAGE_FADE_FOV] != 0) {
        const float t = M_FadeFraction(stage, STAGE_FADE_FOV);
        current->fov = (end->fov - start->fov) * t + start->fov;
    }
    current->dir = Sse_Vec3Normalize(current->at);
}

static void M_FadeFog(STAGE *const stage)
{
    Timer_TickAt(&stage->fog.time, GameTime_GetSpeed());
    float t = Timer_GetFloat(&stage->fog.time) / (float)stage->fog.frames;
    if (t >= 1.0f) {
        t = 1.0f;
    }
    const STAGE_FOG *const from = &stage->fog.from;
    const STAGE_FOG *const to = &stage->fog.to;
    uint32_t color = 0;
    for (int32_t i = 0; i < 4; i++) {
        const float a = (float)((from->color >> (i * 8)) & 0xff);
        const float b = (float)((to->color >> (i * 8)) & 0xff);
        color |= (uint32_t)(uint8_t)X87_Ftol((b - a) * t + a) << (i * 8);
    }
    stage->fog.current.color = color;
    stage->fog.current.near = (to->near - from->near) * t + from->near;
    stage->fog.current.far = (to->far - from->far) * t + from->far;
    if (stage->fog.time.current >= stage->fog.frames) {
        stage->fog.frames = 0;
    }
}

// Returns the squared distance that objects draw within on stage.
static float M_DrawDistance(const int32_t stage)
{
    switch (stage) {
    case 5:
    case 9:
        return 3062500.0f;
    case 11:
        return 4202500.0f;
    case 12:
    case 15:
        return 6002500.0f;
    default:
        return 1822500.0f;
    }
}

static GFX_VIEW M_FixedView(const SIDE_ID side)
{
    const VIEWPORT *const viewport = &g_Playfield->viewports[side];
    const float mid_x = viewport->width / 2.0f;
    const float half_height = viewport->height / 2.0f;
    const float aspect = viewport->width / viewport->height;
    const float distance = half_height / X87_Tan(M_FIXED_FOV / 2.0f);
    const VEC3 up = { 0.0f, -1.0f, 0.0f };
    const VEC3 at = { mid_x, half_height, 0.0f };
    const VEC3 eye = { mid_x, half_height, distance };
    return (GFX_VIEW) {
        .view = Sse_MatrixLookAtLH(eye, at, up),
        .projection =
            Mat4_PerspectiveFovLH(M_FIXED_FOV, aspect, 1.0f, 10000.0f),
        .viewport = *viewport,
        .id = (uint32_t)ANM_VIEW_CAMERA + (uint32_t)side,
    };
}

// Returns where the stage camera's eye is: offset from eye.
static VEC3 M_Eye(const STAGE *const stage)
{
    const STAGE_CAMERA *const camera = &stage->camera.current;
    return Vec3_Add(camera->offset, camera->eye);
}

// Builds the stage camera's view and sets its right vector. The offset
// moves the eye, not the point that it looks at.
static GFX_VIEW M_StageView(STAGE *const stage)
{
    STAGE_CAMERA *const camera = &stage->camera.current;
    camera->right = Sse_Vec3Normalize(Vec3_Cross(camera->at, camera->up));
    const SIDE_ID side = M_Side(stage);
    const VIEWPORT *const viewport = &g_Playfield->viewports[side];
    const VEC3 at = Vec3_Add(camera->at, camera->eye);
    return (GFX_VIEW) {
        .view = Sse_MatrixLookAtLH(M_Eye(stage), at, camera->up),
        .projection = Mat4_PerspectiveFovLH(
            camera->fov, viewport->width / viewport->height, 30.0f, 1800.0f),
        .viewport = *viewport,
        .id = (uint32_t)ANM_VIEW_STAGE + (uint32_t)side,
    };
}

// Sets side's cameras and makes camera the one that 3D sprites go through.
static GFX_VIEW M_UseCamera(STAGE *const stage, const ANM_CAMERA camera)
{
    const SIDE_ID side = M_Side(stage);
    GFX_VIEW fixed = M_FixedView(side);
    GFX_VIEW view = M_StageView(stage);
    fixed.fog = m_Elems[side].fog;
    view.fog = m_Elems[side].fog;
    Anm_SetCameras(side, &fixed, &view, stage->camera.current.right);
    Anm_SetCamera(side, camera);
    Anm_SetLastCamera(camera);
    return view;
}

// Returns whether the box of object at instance lies in front of the
// camera and near enough. Both sides test against P1's camera, as the
// original does.
static bool M_ObjectVisible(
    const STAGE *const stage, const STAGE_OBJECT *const object,
    const STAGE_INSTANCE *const instance)
{
    const STAGE *const p1 = &m_Stages[SIDE_P1];
    const VEC3 *const pos = &stage->camera.pos;
    VEC3 center = {
        object->pos.x + instance->pos.x - pos->x + object->size.x / 2.0f,
        object->pos.y + instance->pos.y - pos->y + object->size.y / 2.0f,
        object->pos.z + instance->pos.z - pos->z + object->size.z / 2.0f,
    };
    center = Vec3_Sub(center, M_Eye(p1));
    if (Vec3_Dot(center, center) > stage->draw_distance) {
        return false;
    }
    const float distance = Vec3_Dot(center, p1->camera.current.dir);
    const float range = Vec3_Length(object->size) / 2.0f + 1280.0f;
    return distance <= range && distance >= 80.0f;
}

// Returns where the sprite quad of instance draws vm, before projection.
static VEC3 M_QuadPos(
    const STAGE *const stage, const ANM_VM *const vm,
    const STAGE_QUAD *const quad, const STAGE_INSTANCE *const instance)
{
    const VEC3 camera = stage->camera.pos;
    return (VEC3) {
        vm->pos_offset.x + quad->pos.x + instance->pos.x - camera.x,
        vm->pos_offset.y + quad->pos.y + instance->pos.y - camera.y,
        vm->pos_offset.z + quad->pos.z + instance->pos.z - camera.z,
    };
}

// Returns origin, moved to pos, projected to the screen through view.
static VEC3 M_Project(
    const GFX_VIEW *const view, const VEC3 origin, const VEC3 pos)
{
    MAT4 matrix = Mat4_Identity();
    matrix.m[3][0] = pos.x;
    matrix.m[3][1] = pos.y;
    matrix.m[3][2] = pos.z;
    return Sse_Vec3Project(
        origin, &view->viewport, &view->projection, &view->view, &matrix);
}

// Returns how far into the fog distance lies: below the fog, distance
// itself, else the fraction from near to far.
static float M_FogDepth(const STAGE *const stage, const float distance)
{
    const STAGE_FOG *const fog = &stage->fog.current;
    if (fog->near < distance) {
        return (fog->near - distance) / (fog->near - fog->far);
    }
    return distance;
}

static float M_ShakeAngle(const STAGE *const stage, const int32_t period)
{
    // The original multiplies by one folded constant, 2 pi / period.
    const float step = MATH_TWO_PI / (float)period;
    return Timer_GetFloat(&stage->camera.shake.time) * step - MATH_PI;
}

// Returns sin(angle) * scale, rounded once as the original's fmul does.
static float M_ScaledSin(const float angle, const float scale)
{
    float cos = 0.0f;
    float sin = 0.0f;
    X87_SinCosScale(angle, scale, &cos, &sin);
    return sin;
}

// Returns cos(angle) * scale, rounded once.
static float M_ScaledCos(const float angle, const float scale)
{
    float cos = 0.0f;
    float sin = 0.0f;
    X87_SinCosScale(angle, scale, &cos, &sin);
    return cos;
}

static void M_Shake(STAGE *const stage)
{
    STAGE_CAMERA *const camera = &stage->camera.current;
    int32_t period = 480;
    switch (stage->camera.shake.mode) {
    case STAGE_SHAKE_SWAY:
        camera->offset.x = M_ScaledSin(M_ShakeAngle(stage, period), 40.0f);
        break;
    case STAGE_SHAKE_SWAY_TILT: {
        const float angle = M_ShakeAngle(stage, period);
        camera->offset.x = M_ScaledSin(angle, 70.0f);
        camera->up.x = -M_ScaledSin(angle, 0.1f);
        break;
    }
    case STAGE_SHAKE_ROLL: {
        period = 4800;
        const float angle = M_ShakeAngle(stage, period);
        camera->up.x = X87_Sin(angle);
        camera->up.z = X87_Cos(angle);
        break;
    }
    case STAGE_SHAKE_CIRCLE: {
        period = 2048;
        const float angle = M_ShakeAngle(stage, period);
        camera->offset.x = M_ScaledSin(angle, 30.0f);
        camera->offset.z = M_ScaledCos(angle, 30.0f);
        // The original tilts from the sine it stored as a float.
        camera->up.x = X87_Sin(angle) * -0.1f;
        break;
    }
    default:
        return;
    }
    Timer_TickAt(&stage->camera.shake.time, GameTime_GetSpeed());
    if (stage->camera.shake.time.current >= period) {
        Timer_Set(&stage->camera.shake.time, 0);
    }
}

// Counts the flash down, tinting the stage while it runs.
static void M_RunFlash(STAGE *const stage)
{
    if (stage->flash.mode == STAGE_FLASH_NONE) {
        return;
    }
    if (--stage->flash.frames <= 0) {
        stage->flash.mode = STAGE_FLASH_NONE;
        stage->flash.frames = 0;
        return;
    }
    if (stage->flash.mode == STAGE_FLASH_RED) {
        stage->tint = COLOR_ARGB(0x80, 0xf0, 0x00, 0x00);
    } else if (stage->flash.mode == STAGE_FLASH_BLUE) {
        stage->tint = COLOR_ARGB(0x80, 0x30, 0x30, 0x40);
    }
}

static CHAIN_STATUS M_Update(void *const arg)
{
    STAGE *const stage = arg;
    const SIDE_ID side = M_Side(stage);
    M_RunFlash(stage);
    if (Session_IsHeld()) {
        return CHAIN_CONTINUE;
    }
    if (g_Session->match.frozen[side]) {
        stage->tint = M_FROZEN_TINT;
        return CHAIN_CONTINUE;
    }
    Playfield_SetCamera(side);
    if (stage->data.script == nullptr) {
        return CHAIN_CONTINUE;
    }
    if (stage->script.label != 0) {
        M_GoToLabel(stage);
    }
    const STAGE_INSTR *const instr = M_RunScript(stage);
    M_FadeCamera(stage);
    M_Shake(stage);
    if (stage->fog.frames != 0) {
        M_FadeFog(stage);
    }
    if (instr->opcode != STAGE_OP_WAIT) {
        Timer_TickAt(&stage->script.time, GameTime_GetSpeed());
    }
    M_StepObjects(stage);
    if (stage->spell_card.state >= 1) {
        if (stage->spell_card.frames == 60) {
            stage->spell_card.state++;
        }
        stage->spell_card.frames++;
        for (int32_t i = 0; i < STAGE_SPELL_SPRITE_COUNT; i++) {
            Anm_Step(&stage->spell_card.sprites[i]);
        }
    }
    for (int32_t i = 0; i < 3; i++) {
        if (stage->layers[i].sprite > 0) {
            Anm_Step(&stage->layers[i]);
        }
    }
    if (stage->layers[2].sprite > 0) {
        stage->clear_color = stage->layers[2].color;
    }
    stage->frames++;
    return CHAIN_CONTINUE;
}

static GFX_COLOR M_Rgba(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
}

// Returns color faded depth of the way into the fog's color, and its alpha
// faded out as far.
static uint32_t M_FadeIntoFog(
    const STAGE *const stage, const uint32_t color, const float depth)
{
    const uint32_t fog = stage->fog.current.color;
    uint32_t faded = 0;
    for (int32_t i = 0; i < 3; i++) {
        const int32_t c = (int32_t)((color >> (i * 8)) & 0xff);
        const int32_t f = (int32_t)((fog >> (i * 8)) & 0xff);
        const uint8_t step = (uint8_t)X87_Ftol((float)(c - f) * depth);
        faded |= (uint32_t)(uint8_t)(c - step) << (i * 8);
    }
    const uint8_t alpha =
        (uint8_t)X87_Ftol((float)(color >> 24) * (1.0f - depth));
    return faded | (uint32_t)alpha << 24;
}

// Draws vm at its position projected through the stage camera, sized
// along the view's x axis and faded by hand into the fog. Projects origin,
// not the position itself: see M_DrawLine.
static void M_DrawProjected(
    const STAGE *const stage, ANM_VM *const vm, const STAGE_QUAD *const quad,
    const GFX_VIEW *const view, const VEC3 origin, const uint32_t part)
{
    const VEC3 center = M_Project(view, origin, vm->pos);
    const VEC3 right = Sse_Vec3Normalize(
        (VEC3) { view->view.m[0][0], view->view.m[0][1], view->view.m[0][2] });
    const float width =
        quad->width != 0.0f ? quad->width : vm->sprite_data->width;
    // The original scales the width first, then the axis by it.
    const float scaled = width * vm->scale_x;
    const VEC3 side = Vec3_Add(vm->pos, Vec3_Scale(right, scaled));
    const VEC3 edge = M_Project(view, origin, side);
    vm->scale_x = Vec3_Length(Vec3_Sub(edge, center)) / width;
    vm->scale_y = vm->scale_x;
    if (width < 0.0f) {
        vm->scale_y = -vm->scale_y;
    }
    const float distance = Vec3_Length(Vec3_Sub(vm->pos, M_Eye(stage)));
    const uint32_t color = vm->color;
    if (stage->fog.current.near < distance) {
        const float depth = M_FogDepth(stage, distance);
        if (depth >= 1.0f) {
            return;
        }
        vm->color = M_FadeIntoFog(stage, color, depth);
    }
    vm->pos = center;
    if (vm->pos.z >= 0.0f && vm->pos.z <= 1.0f) {
        ANM_DRAW draw = Playfield_GetDraw(M_Side(stage));
        draw.depth_test = m_DepthTest;
        draw.part = part;
        Anm_DrawNoRound(vm, &draw);
    }
    vm->color = color;
}

// Sets a pair of vertices of a line quad: at pos, half wide across the
// screen, in the sprite's color faded into the fog. Past the far plane
// the pair keeps the colors in kept, made clear.
static void M_PlaceLineEnd(
    const STAGE *const stage, const ANM_VM *const vm,
    const GFX_VIEW *const view, const VEC3 origin, const VEC3 pos,
    const float width, uint32_t *const kept, ANM_STRIP_VERTEX *const pair)
{
    const VEC3 right = Sse_Vec3Normalize(
        (VEC3) { view->view.m[0][0], view->view.m[0][1], view->view.m[0][2] });
    const VEC3 side = Vec3_Add(pos, Vec3_Scale(right, width));
    const VEC3 center = M_Project(view, origin, pos);
    const VEC3 edge = M_Project(view, origin, side);
    pair[0].pos = center;
    pair[1].pos.x = Vec3_Length(Vec3_Sub(edge, center)) / 2.0f;
    const float distance = Vec3_Length(Vec3_Sub(pos, M_Eye(stage)));
    const bool fogged = stage->fog.current.near < distance;
    const float depth = fogged ? M_FogDepth(stage, distance) : 0.0f;
    if (fogged && depth >= 1.0f) {
        kept[0] &= 0xffffffu;
        kept[1] &= 0xffffffu;
    } else {
        const uint32_t color = vm->color;
        kept[0] = fogged ? M_FadeIntoFog(stage, color, depth) : color;
        kept[1] = kept[0];
    }
    pair[0].color = kept[0];
    pair[1].color = kept[1];
}

// Draws a line quad: a strip from its start to its end, its width at
// each end projected across the screen. Projects origin at each end, and
// leaves in it the strip's direction on screen, which the original's
// later projections of the layer then project in place of the origin.
static void M_DrawLine(
    const STAGE *const stage, const ANM_VM *const vm,
    const STAGE_QUAD *const quad, const STAGE_INSTANCE *const instance,
    const GFX_VIEW *const view, VEC3 *const origin, const uint32_t part)
{
    const VEC3 camera = stage->camera.pos;
    const VEC3 start = Vec3_Sub(Vec3_Add(quad->pos, instance->pos), camera);
    const VEC3 end = Vec3_Sub(Vec3_Add(quad->end, instance->pos), camera);
    const float width =
        quad->width != 0.0f ? quad->width : vm->sprite_data->width;
    ANM_STRIP_VERTEX vertices[4] = {};
    M_PlaceLineEnd(
        stage, vm, view, *origin, start, width, &m_LineColors[0], vertices);
    M_PlaceLineEnd(
        stage, vm, view, *origin, end, width, &m_LineColors[2], &vertices[2]);
    const VEC3 a = vertices[0].pos;
    const VEC3 b = vertices[2].pos;
    const float half_a = vertices[1].pos.x;
    const float half_b = vertices[3].pos.x;
    const VEC3 delta = Vec3_Sub(b, a);
    *origin = delta;
    const float length = X87_Sqrt(delta.x * delta.x + delta.y * delta.y);
    if (length < 0.00001f) {
        return;
    }
    *origin = Vec3_Scale(delta, 1.0f / length);
    if (a.z < 0.0f || a.z > 1.0f || b.z < 0.0f || b.z > 1.0f) {
        return;
    }
    const VEC3 along = *origin;
    vertices[0].pos =
        (VEC3) { along.y * half_a + a.x, a.y - along.x * half_a, a.z };
    vertices[1].pos =
        (VEC3) { a.x - along.y * half_a, along.x * half_a + a.y, a.z };
    vertices[2].pos =
        (VEC3) { along.y * half_b + b.x, b.y - along.x * half_b, b.z };
    vertices[3].pos =
        (VEC3) { b.x - along.y * half_b, along.x * half_b + b.y, b.z };
    const ANM_SPRITE *const sprite = vm->sprite_data;
    vertices[0].uv.x = sprite->u0 + vm->uv_scroll_x;
    vertices[2].uv.x = vertices[0].uv.x;
    vertices[1].uv.x = sprite->u1 + vm->uv_scroll_x;
    vertices[3].uv.x = vertices[1].uv.x;
    vertices[0].uv.y = sprite->v0 + vm->uv_scroll_y;
    vertices[1].uv.y = vertices[0].uv.y;
    vertices[2].uv.y = sprite->v1 + vm->uv_scroll_y;
    vertices[3].uv.y = vertices[2].uv.y;
    ANM_DRAW draw = Playfield_GetDraw(M_Side(stage));
    draw.depth_test = m_DepthTest;
    draw.part = part;
    Anm_DrawStrip(vm, vertices, 4, &draw);
}

static void M_DrawLayer(STAGE *const stage, const int32_t layer)
{
    const GFX_VIEW view = M_UseCamera(stage, ANM_CAMERA_STAGE);
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.view = view;
    draw.depth_test = m_DepthTest;
    draw.interpolate = true;
    draw.shake = g_Playfield->shakes[M_Side(stage)];
    VEC3 origin = {};
    for (int32_t i = 0; i < stage->data.instance_count; i++) {
        const STAGE_INSTANCE *const instance = &stage->data.instances[i];
        const STAGE_OBJECT *const object =
            &stage->data.objects[instance->object];
        if (object->layer != layer
            || !M_ObjectVisible(stage, object, instance)) {
            continue;
        }
        for (int32_t j = 0; j < object->quad_count; j++) {
            draw.part = (uint32_t)i << 16 | (uint32_t)j;
            const STAGE_QUAD *const quad = &object->quads[j];
            ANM_VM *const vm = &stage->data.sprites[quad->sprite];
            if (vm->sprite_data == nullptr) {
                continue;
            }
            if (quad->type == STAGE_QUAD_LINE) {
                M_DrawLine(
                    stage, vm, quad, instance, &view, &origin, draw.part);
                continue;
            }
            if (quad->type != STAGE_QUAD_SPRITE) {
                continue;
            }
            vm->pos = M_QuadPos(stage, vm, quad, instance);
            if (quad->width != 0.0f) {
                vm->scale_x = quad->width / vm->sprite_data->width;
            }
            if (quad->height != 0.0f) {
                vm->scale_y = quad->height / vm->sprite_data->height;
            }
            if ((vm->auto_rotate & 0xf) == 2) {
                M_DrawProjected(stage, vm, quad, &view, origin, draw.part);
            } else {
                Anm_Draw3D(vm, &draw);
            }
        }
    }
}

// Returns color modulated by tint, channel by channel: alpha too, or not.
static uint32_t M_Modulate(
    const uint32_t color, const uint32_t tint, const bool alpha)
{
    uint32_t modulated = alpha ? 0 : color & 0xff000000u;
    const int32_t end = alpha ? 32 : 24;
    for (int32_t shift = 0; shift < end; shift += 8) {
        uint32_t channel =
            ((color >> shift) & 0xffu) * ((tint >> shift) & 0xffu) >> 7;
        if (channel >= 0x100) {
            channel = 0xff;
        }
        modulated |= channel << shift;
    }
    return modulated;
}

// Clears the play area to the fog color, or blends the fog color over the
// screen's play area while the clear color is not opaque but set, and
// clears the depth.
static void M_Clear(const STAGE *const stage, const bool modulate)
{
    const SIDE_ID side = M_Side(stage);
    const VIEWPORT *const viewport = &g_Playfield->viewports[side];
    const uint32_t id = (uint32_t)ANM_VIEW_PLAY_AREA + (uint32_t)side;
    GFX_VIEW view = Anm_GetScreenView(*viewport, id);
    Gfx_SetView(&view);
    uint32_t color = stage->fog.current.color;
    if ((stage->clear_color & 0xff000000u) == 0xff000000u) {
        if (modulate) {
            color = M_Modulate(color, stage->tint, true);
        }
        Gfx_Clear(GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH, M_Rgba(color));
        return;
    }
    if (stage->clear_color != 0) {
        // The original's rectangle, 32, 16 to 416, 464, is the play area of
        // th08: it reaches past P1's viewport into P2's.
        const int32_t left = (int32_t)viewport->x;
        const int32_t right = (int32_t)(viewport->x + viewport->width);
        const int32_t x0 = left > 32 ? left : 32;
        const int32_t x1 = right < 416 ? right : 416;
        if (x1 > x0) {
            Anm_DrawRect((GFX_RECT) { x0, 16, x1 - x0, 448 }, color);
            Gfx_SetView(&view);
        }
    }
    Gfx_Clear(GFX_CLEAR_DEPTH, M_Rgba(stage->clear_color));
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    STAGE *const stage = arg;
    const SIDE_ID side = M_Side(stage);
    Anm_SetLastCamera(-1);
    const bool modulate = (stage->tint >> 24) != 0;
    if (modulate) {
        Anm_SetColorModulation(stage->tint);
    }
    M_Clear(stage, modulate);
    if (stage->spell_card.state <= 1) {
        const ANM_DRAW draw = Playfield_GetDraw(side);
        const VEC3 left = { g_Playfield->area.x, 0.0f, 0.0f };
        stage->layers[0].pos.x = Playfield_ToScreen(side, left).x;
        stage->layers[0].pos.z = 0.99f;
        for (int32_t i = 0; i < 2; i++) {
            if (stage->layers[i].sprite > 0) {
                Anm_Draw(&stage->layers[i], &draw);
            }
        }
    }
    m_DepthTest = GFX_DEPTH_LESS_EQUAL;
    const uint32_t color = stage->fog.current.color;
    GFX_FOG *const fog = &m_Elems[side].fog;
    *fog = (GFX_FOG) {
        .enabled = true,
        .begin = stage->fog.current.near,
        .end = stage->fog.current.far,
        .color =
            M_Rgba(modulate ? M_Modulate(color, stage->tint, false) : color),
    };
    memcpy(m_LineColors, m_FirstLineColors, sizeof(m_LineColors));
    if (stage->spell_card.state <= 1) {
        M_DrawLayer(stage, 0);
        M_DrawLayer(stage, 1);
    }
    Anm_ResetColorModulation();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    STAGE *const stage = arg;
    const SIDE_ID side = M_Side(stage);
    memset(m_LineColors, 0, sizeof(m_LineColors));
    if (stage->spell_card.state <= 1) {
        M_DrawLayer(stage, 2);
        M_DrawLayer(stage, 3);
    }
    m_DepthTest = GFX_DEPTH_ALWAYS;
    if ((stage->tint >> 24) != 0) {
        Anm_SetColorModulation(stage->tint);
    }
    stage->tint = M_NO_TINT;
    if (stage->spell_card.state >= 1) {
        ANM_DRAW draw = Playfield_GetDraw(side);
        for (int32_t i = 0; i < STAGE_SPELL_SPRITE_COUNT; i++) {
            ANM_VM *const vm = &stage->spell_card.sprites[i];
            vm->pos = Playfield_ToScreen(side, vm->pos_offset);
            draw.part = (uint32_t)i;
            Anm_Draw(vm, &draw);
        }
    }
    M_UseCamera(stage, ANM_CAMERA_FIXED);
    Anm_ResetColorModulation();
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    STAGE *const stage = arg;
    Gfx_CutViews();
    const int32_t index = g_Session->match.stage;
    FAIL_IF(
        index < 0 || index >= (int32_t)(sizeof(m_Paths) / sizeof(m_Paths[0])),
        "no stage %d", index);
    Timer_Set(&stage->script.time, 0);
    stage->script.index = 0;
    stage->camera.pos = (VEC3) {};
    stage->fog.frames = 0;
    const RESULT result = M_Load(stage, index);
    if (!IS_OK(result)) {
        M_Release(stage);
        return result;
    }
    stage->fog.current = (STAGE_FOG) {
        .near = 200.0f,
        .far = 500.0f,
        .color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00),
    };
    // The cameras start as the original's App sets them up for each match.
    STAGE_CAMERA *const camera = &stage->camera.current;
    camera->eye = (VEC3) { 0.0f, 0.0f, 1000.0f };
    camera->at = (VEC3) { 0.0f, 0.0f, 0.0f };
    camera->up = (VEC3) { 0.0f, 1.0f, 0.0f };
    camera->offset = (VEC3) { 0.0f, 0.0f, 0.0f };
    camera->fov = M_FOV;
    stage->camera.shake.mode = STAGE_SHAKE_NONE;
    for (int32_t i = 0; i < STAGE_FADE_COUNT; i++) {
        stage->camera.frames[i] = 0;
        Timer_Set(&stage->camera.time[i], 0);
    }
    stage->script.label = 0;
    stage->draw_distance = M_DrawDistance(index);
    stage->spell_card.state = 0;
    return OK;
}

static void M_Deleted(void *const arg)
{
    M_Release(arg);
}

RESULT Stage_Register(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    STAGE *const stage = &m_Stages[side];
    M_ELEMS *const elems = &m_Elems[side];
    memset(stage, 0, sizeof(*stage));
    Chain_InitElem(&elems->calc, M_Update, stage);
    elems->calc.added = M_Added;
    elems->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&elems->calc, (int16_t)(M_CALC_PRIORITY + side)));
    Chain_InitElem(&elems->draw, M_Draw, stage);
    MUST(Chain_AddDraw(&elems->draw, (int16_t)(M_DRAW_PRIORITY + side)));
    Chain_InitElem(&elems->draw2, M_Draw2, stage);
    return Chain_AddDraw(&elems->draw2, (int16_t)(M_DRAW2_PRIORITY + side));
}

void Stage_Remove(const SIDE_ID side)
{
    Chain_Remove(&m_Elems[side].calc);
    Chain_Remove(&m_Elems[side].draw);
    Chain_Remove(&m_Elems[side].draw2);
}

void Stage_Reset(const SIDE_ID side)
{
    m_Stages[side].spell_card.state = 0;
}

void Stage_Flash(
    const SIDE_ID side, const STAGE_FLASH flash, const int32_t frames)
{
    m_Stages[side].flash.mode = flash;
    m_Stages[side].flash.frames = frames;
}

void Stage_StartSpellCard(const SIDE_ID side, const int32_t first_script)
{
    STAGE *const stage = &m_Stages[side];
    stage->spell_card.state = 1;
    stage->spell_card.frames = 0;
    for (int32_t i = 0; i < STAGE_SPELL_SPRITE_COUNT; i++) {
        Anm_StartScript(&stage->spell_card.sprites[i], first_script + i);
    }
}

void Stage_JumpToLabel(const SIDE_ID side, const int32_t label)
{
    m_Stages[side].script.label = label;
}
