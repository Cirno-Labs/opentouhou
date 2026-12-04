// Implements th06/anm/anm.h: records loads and releases in fake_Anm and
// runs no scripts.
#include "th06/anm.h"

#include "tests/th06/fakes/fake.h"

#include "core/base/color.h"

FAKE_ANM fake_Anm;

static ANM_SCRIPT m_Scripts[ANM_SCRIPT_COUNT];
static ANM_SPRITE m_Sprites[ANM_SPRITE_COUNT];

void Anm_RenewPresentation(ANM_VM *const vm)
{
    vm->presentation_generation = ++fake_Anm.generation;
}

void Anm_Init(const ALLOCATOR *const allocator)
{
}

void Anm_Shutdown(void)
{
}

RESULT Anm_Load(
    const int32_t slot, const char *const path, const int32_t first_sprite)
{
    if (fake_Anm.load_count < FAKE_MAX_CALLS) {
        fake_Anm.loads[fake_Anm.load_count++] = (FAKE_ANM_LOAD) {
            .slot = slot,
            .path = path,
            .first_sprite = first_sprite,
        };
    }
    return fake_Anm.fail_slot == slot ? FAIL("fake load failure") : OK;
}

void Anm_Free(const int32_t slot)
{
    if (fake_Anm.release_count < FAKE_MAX_CALLS) {
        fake_Anm.releases[fake_Anm.release_count++] = slot;
    }
}

void Anm_ClearMenuScripts(void)
{
}

const ANM_SCRIPT *Anm_GetScript(const int32_t index)
{
    return &m_Scripts[index];
}

void Anm_SetScriptEntry(const int32_t index, const ANM_SCRIPT *const script)
{
    m_Scripts[index] = *script;
}

const ANM_SPRITE *Anm_GetSpriteEntry(const int32_t index)
{
    return &m_Sprites[index];
}

void Anm_SetSpriteEntry(const int32_t index, const ANM_SPRITE *const sprite)
{
    m_Sprites[index] = *sprite;
}

void Anm_ClearVm(ANM_VM *const vm)
{
    *vm = (ANM_VM) {};
    Anm_RenewPresentation(vm);
    vm->sprite = -1;
}

void Anm_InitVm(ANM_VM *const vm)
{
    vm->anchor = 0;
    vm->scale_x = 1.0f;
    vm->scale_y = 1.0f;
    vm->color = COLOR_WHITE;
    vm->shown = true;
    vm->visible = true;
    Timer_Init(&vm->script_time);
}

void Anm_SetSprite(ANM_VM *const vm, const int32_t sprite)
{
    vm->sprite = (int16_t)sprite;
    vm->sprite_data = &m_Sprites[sprite];
}

void Anm_StartScript(ANM_VM *const vm, const int32_t script)
{
    vm->script_index = (int16_t)script;
}

void Anm_StartScriptAtOrigin(ANM_VM *const vm, const int32_t script)
{
    vm->script_index = (int16_t)script;
}

bool Anm_Step(ANM_VM *const vm)
{
    return false;
}
