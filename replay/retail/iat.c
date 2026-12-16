#include "replay/retail/iat.h"

#include <string.h>

static bool M_Patch(
    const HMODULE module, const char *const dll, const char *const name,
    const uint16_t ordinal, const uintptr_t hook, uintptr_t *const original)
{
    uint8_t *base = (uint8_t *)module;
    IMAGE_DOS_HEADER *dos_header = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt_headers =
        (IMAGE_NT_HEADERS *)(base + dos_header->e_lfanew);
    IMAGE_DATA_DIRECTORY import_dir =
        nt_headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (import_dir.VirtualAddress == 0) {
        return false;
    }

    IMAGE_IMPORT_DESCRIPTOR *descriptor =
        (IMAGE_IMPORT_DESCRIPTOR *)(base + import_dir.VirtualAddress);
    for (; descriptor->Name != 0; descriptor++) {
        const char *dll_name = (const char *)(base + descriptor->Name);
        if (_stricmp(dll_name, dll) != 0) {
            continue;
        }

        uintptr_t name_thunk_rva = descriptor->OriginalFirstThunk != 0
            ? descriptor->OriginalFirstThunk
            : descriptor->FirstThunk;
        IMAGE_THUNK_DATA *name_thunk =
            (IMAGE_THUNK_DATA *)(base + name_thunk_rva);
        IMAGE_THUNK_DATA *address_thunk =
            (IMAGE_THUNK_DATA *)(base + descriptor->FirstThunk);
        for (; name_thunk->u1.AddressOfData != 0;
             name_thunk++, address_thunk++) {
            const bool by_ordinal =
                (name_thunk->u1.Ordinal & IMAGE_ORDINAL_FLAG) != 0;
            if (name != nullptr) {
                if (by_ordinal) {
                    continue;
                }
                IMAGE_IMPORT_BY_NAME *import_name =
                    (IMAGE_IMPORT_BY_NAME *)(base
                                             + name_thunk->u1.AddressOfData);
                if (strcmp((const char *)import_name->Name, name) != 0) {
                    continue;
                }
            } else {
                if (!by_ordinal
                    || IMAGE_ORDINAL(name_thunk->u1.Ordinal) != ordinal) {
                    continue;
                }
            }

            uintptr_t *slot = (uintptr_t *)&address_thunk->u1.Function;
            DWORD old_protect;
            if (!VirtualProtect(
                    slot, sizeof(*slot), PAGE_READWRITE, &old_protect)) {
                return false;
            }
            *original = *slot;
            *slot = hook;
            VirtualProtect(slot, sizeof(*slot), old_protect, &old_protect);
            return true;
        }
        return false;
    }
    return false;
}

bool Iat_Patch(
    HMODULE module, const char *dll, const char *name, uintptr_t hook,
    uintptr_t *original)
{
    return M_Patch(module, dll, name, 0, hook, original);
}

bool Iat_PatchOrdinal(
    HMODULE module, const char *dll, uint16_t ordinal, uintptr_t hook,
    uintptr_t *original)
{
    return M_Patch(module, dll, nullptr, ordinal, hook, original);
}
