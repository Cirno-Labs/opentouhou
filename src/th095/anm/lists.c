#include "th095/anm/lists.h"

#include "th095/anm/file.h"
#include "th095/anm/texture.h"

#include "core/base/log.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    ANM_VM pool[ANM_POOL_SIZE];
    bool pool_used[ANM_POOL_SIZE];
    int32_t next_free;
    ANM_ID next_id;
    ANM_VM *head;
    ANM_VM *tail;
    ANM_VM *layers[ANM_LAYER_COUNT];
} M_STATE;

static M_STATE *m_State;
// Set while a photo holds play: the update steps only the VMs that
// ignore_photo_hold marks and removes none.
static bool m_PhotoHold;
static bool m_PhotoCapturing;
static bool m_PhotoTransition;
static const ALLOCATOR *m_Allocator;

static ANM_VM *M_Allocate(void)
{
    for (int32_t i = 0; i < ANM_POOL_SIZE; i++) {
        const int32_t slot = (m_State->next_free + i) % ANM_POOL_SIZE;
        if (!m_State->pool_used[slot]) {
            m_State->pool_used[slot] = true;
            m_State->next_free = (slot + 1) % ANM_POOL_SIZE;
            return &m_State->pool[slot];
        }
    }
    return nullptr;
}

static void M_Release(ANM_VM *const vm)
{
    if (vm->prev == nullptr) {
        m_State->head = vm->next;
    } else {
        vm->prev->next = vm->next;
    }
    if (vm->next == nullptr) {
        m_State->tail = vm->prev;
    } else {
        vm->next->prev = vm->prev;
    }
    Mem_Free(vm->strip);
    Mem_Free(vm->ring);
    memset(vm, 0, sizeof(*vm));
    m_State->pool_used[vm - m_State->pool] = false;
}

static ANM_ID M_Register(ANM_VM *const vm)
{
    vm->next = nullptr;
    vm->prev = m_State->tail;
    if (m_State->tail == nullptr) {
        m_State->head = vm;
    } else {
        m_State->tail->next = vm;
    }
    m_State->tail = vm;
    m_State->next_id++;
    if (m_State->next_id == 0) {
        m_State->next_id++;
    }
    vm->id = m_State->next_id;
    return vm->id;
}

void Anm_Init(const ALLOCATOR *const allocator)
{
    m_Allocator = allocator;
    m_State = Allocator_AllocZ(allocator, sizeof(M_STATE));
}

void Anm_Shutdown(void)
{
    for (int32_t slot = 0; slot < ANM_FILE_COUNT; slot++) {
        Anm_Free(slot);
    }
    if (m_State == nullptr) {
        return;
    }
    while (m_State->head != nullptr) {
        M_Release(m_State->head);
    }
    Allocator_Free(m_Allocator, m_State, sizeof(M_STATE));
    m_State = nullptr;
}

ANM_ID Anm_Spawn(const int32_t slot, const int32_t script)
{
    return Anm_SpawnAt(slot, script, (VEC3) {});
}

ANM_ID Anm_SpawnAt(const int32_t slot, const int32_t script, const VEC3 pos)
{
    ANM_VM *const vm = M_Allocate();
    if (vm == nullptr) {
        LOG_WARNING("the ANM pool of %d VMs is full", ANM_POOL_SIZE);
        return 0;
    }
    Anm_StartScript(vm, slot, script);
    // The original places the VM only after its first frame ran.
    vm->pos_offset = pos;
    return M_Register(vm);
}

ANM_VM *Anm_Find(const ANM_ID id)
{
    if (id == 0 || m_State == nullptr) {
        return nullptr;
    }
    for (ANM_VM *vm = m_State->head; vm != nullptr; vm = vm->next) {
        if (vm->id == id) {
            return vm;
        }
    }
    return nullptr;
}

void Anm_Remove(ANM_ID *const id)
{
    ANM_VM *const vm = Anm_Find(*id);
    if (vm != nullptr) {
        vm->removing = true;
    }
    *id = 0;
}

void Anm_Interrupt(const ANM_ID id, const int16_t interrupt)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        vm->pending_interrupt = interrupt;
    }
}

void Anm_RemoveFile(const int32_t slot)
{
    if (m_State == nullptr) {
        return;
    }
    for (ANM_VM *vm = m_State->head; vm != nullptr; vm = vm->next) {
        if (vm->file == slot) {
            vm->removing = true;
        }
    }
}

void Anm_Update(void)
{
    ANM_VM *tails[ANM_LAYER_COUNT] = {};
    memset(m_State->layers, 0, sizeof(m_State->layers));
    ANM_VM *next = nullptr;
    for (ANM_VM *vm = m_State->head; vm != nullptr; vm = next) {
        next = vm->next;
        const bool held =
            (m_PhotoHold || m_PhotoTransition) && !vm->ignore_photo_hold;
        if (!held && (vm->removing || Anm_Step(vm))) {
            M_Release(vm);
            continue;
        }
        const int32_t layer = vm->layer % ANM_LAYER_COUNT;
        vm->next_in_layer = nullptr;
        if (tails[layer] == nullptr) {
            m_State->layers[layer] = vm;
        } else {
            tails[layer]->next_in_layer = vm;
        }
        tails[layer] = vm;
    }
}

void Anm_SetPhotoHold(const bool held)
{
    m_PhotoHold = held;
}

bool Anm_IsPhotoHeld(void)
{
    return m_PhotoHold;
}

void Anm_SetPhotoCapturing(const bool capturing)
{
    m_PhotoCapturing = capturing;
}

bool Anm_IsPhotoCapturing(void)
{
    return m_PhotoCapturing;
}

ANM_VM *Anm_GetLayer(const int32_t layer)
{
    if (m_State == nullptr || layer < 0 || layer >= ANM_LAYER_COUNT) {
        return nullptr;
    }
    return m_State->layers[layer];
}

void Anm_SetPhotoTransition(const bool active)
{
    m_PhotoTransition = active;
}

bool Anm_IsPhotoTransition(void)
{
    return m_PhotoTransition;
}
