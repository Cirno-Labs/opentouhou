#pragma once

#include "th095/anm/vm.h"

#include "core/base/memory.h"
#include "core/math/vec.h"

#include <stdint.h>

#define ANM_POOL_SIZE 0x1000

// The manager's list draws in ANM_LAYER_COUNT layers, which the VMs'
// scripts pick; every VM starts in layer 0.
#define ANM_LAYER_COUNT 9

// Sets up the VM pool, allocated from allocator.
void Anm_Init(const ALLOCATOR *allocator);

// Releases every VM, file and texture.
void Anm_Shutdown(void);

// Takes a VM from the pool, starts script of the file in slot on it at the
// origin and puts it at the end of the list. Returns its id, or 0 when the
// pool is full.
ANM_ID Anm_Spawn(int32_t slot, int32_t script);

// Like Anm_Spawn, with the VM's pos_offset at pos as its script starts.
ANM_ID Anm_SpawnAt(int32_t slot, int32_t script, VEC3 pos);

// Returns the VM of the list that id names, or nullptr for none.
ANM_VM *Anm_Find(ANM_ID id);

// Marks the VM that *id names for removal and sets *id to 0.
void Anm_Remove(ANM_ID *id);

// Sends interrupt to the VM that id names. Does nothing when id names no
// VM.
void Anm_Interrupt(ANM_ID id, int16_t interrupt);

// Marks every VM of the list that runs a script of the file in slot for
// removal.
void Anm_RemoveFile(int32_t slot);

// Steps every VM of the list, removes those marked for removal or whose
// script ended, and lists the others in their layers.
void Anm_Update(void);

// Holds the VMs of the list while held: Anm_Update then steps only those
// with ignore_photo_hold and removes none, but still lists them all in
// their layers. The camera holds them while a photo is taken.
void Anm_SetPhotoHold(bool held);

// Returns whether a photo holds the list: the stage and Aya hold with it.
bool Anm_IsPhotoHeld(void);

// Marks the first calcs of a photo's hold, before the photo shows, in
// which the ASCII text counts no calcs.
void Anm_SetPhotoCapturing(bool capturing);

bool Anm_IsPhotoCapturing(void);

// Holds the VMs of the list as Anm_SetPhotoHold does while a photo
// transition stands play still; the enemies move on.
void Anm_SetPhotoTransition(bool active);

// Returns whether a photo transition stands play still.
bool Anm_IsPhotoTransition(void);

// Returns the first VM of layer as the last update listed it, or nullptr.
ANM_VM *Anm_GetLayer(int32_t layer);
