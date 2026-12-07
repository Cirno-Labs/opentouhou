#include "core/archive/read.h"

#include "core/archive/format.h"
#include "core/base/array.h"
#include "core/base/hash_map.h"
#include "core/base/string.h"
#include "core/io/path.h"
#include "core/vfs/normalize.h"

#include <stdatomic.h>
#include <string.h>

struct ARCHIVE_ENTRY {
    char *name;
    size_t size;
    uint32_t mode;
    void *data;
    size_t data_size;
};

typedef ARRAY(ARCHIVE_ENTRY) ARCHIVE_ENTRY_ARRAY;
typedef HASH_MAP(const char *, int32_t) ARCHIVE_INDEX;

struct ARCHIVE_TABLE {
    ARCHIVE_ENTRY_ARRAY entries;
    const ALLOCATOR *allocator;
};

struct ARCHIVE {
    VFS_SOURCE base;
    atomic_int references;
    const ARCHIVE_FORMAT *format;
    READER reader;
    ARCHIVE_TABLE table;
    // Maps the lookup key of each entry to its index, as the format looks
    // names up.
    ARCHIVE_INDEX by_key;
    // Maps each entry that is not a directory to its index, by the path the
    // VFS source finds it at.
    ARCHIVE_INDEX by_source_path;
    // Holds the directory that the VFS source covers, or nullptr before
    // Archive_ToSource.
    char *root;
    const ALLOCATOR *allocator;
};

typedef struct {
    ARCHIVE *archive;
    READER backing;
    READER entry;
} M_ENTRY_STREAM;

static RESULT M_StreamRead(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    M_ENTRY_STREAM *const stream = user;
    Reader_Seek(&stream->entry, offset);
    Reader_ReadBytes(&stream->entry, out, size);
    return Reader_Result(&stream->entry);
}

static void M_StreamClose(void *const user)
{
    M_ENTRY_STREAM *const stream = user;
    ARCHIVE *const archive = stream->archive;
    Reader_Close(&stream->entry);
    Reader_Close(&stream->backing);
    Allocator_Free(archive->allocator, stream, sizeof(*stream));
    Archive_Close(archive);
}

static const READER_SOURCE_FUNCS m_StreamFuncs = {
    .read_at = M_StreamRead,
    .close = M_StreamClose,
};

// Folds the ASCII letters of text to lower case in place, matching how the
// VFS normalizes the paths that a source receives.
static void M_FoldAscii(char *const text)
{
    for (char *c = text; *c != '\0'; c++) {
        if (*c >= 'A' && *c <= 'Z') {
            *c = (char)(*c - 'A' + 'a');
        }
    }
}

// Returns the key that the format looks path up by, as a new string that
// Mem_Free releases.
static char *M_Key(const ARCHIVE_LOOKUP lookup, const char *const path)
{
    if (lookup == ARCHIVE_LOOKUP_PATH) {
        return Str_Dup(path);
    }
    char *const key = Str_Dup(Path_GetName(path));
    M_FoldAscii(key);
    return key;
}

static bool M_IsDirectory(const ARCHIVE_ENTRY *const entry)
{
    const size_t length = strlen(entry->name);
    return length > 0 && entry->name[length - 1] == '/';
}

static const char *M_Name(const ARCHIVE *const archive)
{
    return Reader_GetName(&archive->reader);
}

// Returns the entry's name below the source's root, or nullptr when the entry
// is a directory or lies outside the root.
static const char *M_SourceName(
    const ARCHIVE *const archive, const ARCHIVE_ENTRY *const entry)
{
    if (M_IsDirectory(entry) || !Str_StartsWith(entry->name, archive->root)) {
        return nullptr;
    }
    return entry->name + strlen(archive->root);
}

static const ARCHIVE_ENTRY *M_FindSourcePath(
    const ARCHIVE *const archive, const char *const path)
{
    if (archive->format->lookup == ARCHIVE_LOOKUP_LAST_NOCASE) {
        const ARCHIVE_ENTRY *const entry = Archive_Find(archive, path);
        return entry == nullptr || M_SourceName(archive, entry) == nullptr
            ? nullptr
            : entry;
    }
    const int32_t *const index = HashMap_Get(&archive->by_source_path, path);
    return index == nullptr ? nullptr : &archive->table.entries.items[*index];
}

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return M_FindSourcePath((const ARCHIVE *)source, path) != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    Reader_OpenBuffer(out, nullptr, 0, nullptr);
    ARCHIVE *const archive = (ARCHIVE *)source;
    const ARCHIVE_ENTRY *const entry = M_FindSourcePath(archive, path);
    FAIL_IF(entry == nullptr, "%s: %s: not found", source->name, path);
    if (mode == VFS_STREAM && archive->format->open_entry != nullptr) {
        M_ENTRY_STREAM *const stream =
            Allocator_AllocZ(archive->allocator, sizeof(*stream));
        stream->archive = archive;
        RESULT result = Reader_OpenView(&archive->reader, &stream->backing);
        if (IS_OK(result)) {
            result = archive->format->open_entry(
                &stream->backing, entry->data, entry->size, archive->allocator,
                &stream->entry);
        }
        if (!IS_OK(result)) {
            Reader_Close(&stream->backing);
            Allocator_Free(archive->allocator, stream, sizeof(*stream));
            const char *const name = M_Name(archive);
            return name == nullptr
                ? Result_Prefix(result, "%s", entry->name)
                : Result_Prefix(result, "%s: %s", name, entry->name);
        }
        atomic_fetch_add(&archive->references, 1);
        const char *const archive_name = M_Name(archive);
        char *const name = archive_name == nullptr
            ? Str_Dup(entry->name)
            : Str_Format("%s/%s", archive_name, entry->name);
        Reader_OpenSource(out, &m_StreamFuncs, stream, entry->size, name);
        Mem_Free(name);
        return OK;
    }
    uint8_t *data;
    MUST(Archive_Read(archive, entry, &data));
    const char *const archive_name = M_Name(archive);
    char *const name = archive_name == nullptr
        ? Str_Dup(entry->name)
        : Str_Format("%s/%s", archive_name, entry->name);
    Reader_OpenOwnedBuffer(out, data, entry->size, archive->allocator, name);
    Mem_Free(name);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const ARCHIVE *const archive = (const ARCHIVE *)source;
    for (int32_t i = 0; i < archive->table.entries.count; i++) {
        const ARCHIVE_ENTRY *const entry = &archive->table.entries.items[i];
        const char *const source_name = M_SourceName(archive, entry);
        if (source_name == nullptr) {
            continue;
        }
        char *const path = Str_Dup(source_name);
        M_FoldAscii(path);
        const char *const name = VfsNormalize_NameBelow(path, dir);
        if (name != nullptr) {
            visit(user, name);
        }
        Mem_Free(path);
    }
}

static void M_Close(VFS_SOURCE *const source)
{
    Archive_Close((ARCHIVE *)source);
}

static const VFS_SOURCE_FUNCS m_SourceFuncs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

void ArchiveTable_Add(
    ARCHIVE_TABLE *const table, const char *const name, const size_t size,
    const uint32_t mode, const void *const data, const size_t data_size)
{
    void *const record = Allocator_Alloc(table->allocator, data_size);
    if (data_size > 0) {
        memcpy(record, data, data_size);
    }
    Array_Append(
        &table->entries,
        ((ARCHIVE_ENTRY) {
            .name = Str_DupWith(table->allocator, name),
            .size = size,
            .mode = mode,
            .data = record,
            .data_size = data_size,
        }));
}

RESULT Archive_Open(
    const ARCHIVE_FORMAT *const format, READER *const reader,
    const ALLOCATOR *const allocator, ARCHIVE **const out)
{
    *out = nullptr;
    ARCHIVE *const archive = Allocator_AllocZ(allocator, sizeof(*archive));
    atomic_init(&archive->references, 1);
    archive->format = format;
    archive->reader = *reader;
    archive->allocator = allocator;
    archive->table.allocator = allocator;
    Array_Create(&archive->table.entries, allocator);
    HashMap_Create(&archive->by_key, allocator);
    HashMap_Create(&archive->by_source_path, allocator);

    // The format reads through a slice, so that a failed read leaves no error
    // flag on the archive's own reader.
    Reader_Seek(&archive->reader, 0);
    READER whole =
        Reader_Slice(&archive->reader, Reader_Size(&archive->reader));
    RESULT result = format->read_table(&whole, &archive->table);
    if (!IS_OK(result)) {
        const char *const name = M_Name(archive);
        if (name != nullptr) {
            result = Result_Prefix(result, "%s", name);
        }
        Archive_Close(archive);
        return result;
    }
    for (int32_t i = 0; i < archive->table.entries.count; i++) {
        char *const key =
            M_Key(format->lookup, archive->table.entries.items[i].name);
        HashMap_Put(&archive->by_key, key, i);
        Mem_Free(key);
    }
    *out = archive;
    return OK;
}

void Archive_Close(ARCHIVE *const archive)
{
    if (atomic_fetch_sub(&archive->references, 1) != 1) {
        return;
    }
    for (int32_t i = 0; i < archive->table.entries.count; i++) {
        ARCHIVE_ENTRY *const entry = &archive->table.entries.items[i];
        Allocator_Free(
            archive->allocator, entry->name, strlen(entry->name) + 1);
        if (archive->format->free_entry != nullptr) {
            archive->format->free_entry(entry->data);
        }
        Allocator_Free(archive->allocator, entry->data, entry->data_size);
    }
    Array_Free(&archive->table.entries);
    HashMap_Free(&archive->by_key);
    HashMap_Free(&archive->by_source_path);
    Mem_Free(archive->root);
    Reader_Close(&archive->reader);
    Allocator_Free(archive->allocator, archive, sizeof(*archive));
}

int32_t Archive_GetCount(const ARCHIVE *const archive)
{
    return archive->table.entries.count;
}

const ARCHIVE_ENTRY *Archive_GetEntry(
    const ARCHIVE *const archive, const int32_t index)
{
    return Array_Get(&archive->table.entries, index);
}

const ARCHIVE_ENTRY *Archive_Find(
    const ARCHIVE *const archive, const char *const path)
{
    char *const key = M_Key(archive->format->lookup, path);
    const int32_t *const index = HashMap_Get(&archive->by_key, key);
    Mem_Free(key);
    return index == nullptr ? nullptr : &archive->table.entries.items[*index];
}

const char *ArchiveEntry_GetName(const ARCHIVE_ENTRY *const entry)
{
    return entry->name;
}

size_t ArchiveEntry_GetSize(const ARCHIVE_ENTRY *const entry)
{
    return entry->size;
}

uint32_t ArchiveEntry_GetMode(const ARCHIVE_ENTRY *const entry)
{
    return entry->mode;
}

RESULT Archive_Read(
    ARCHIVE *const archive, const ARCHIVE_ENTRY *const entry,
    uint8_t **const out)
{
    *out = nullptr;
    FAIL_IF(
        archive->format->max_entry_size != 0
            && entry->size > archive->format->max_entry_size,
        "%s%s%s: entry is too large to unpack",
        M_Name(archive) == nullptr ? "" : M_Name(archive),
        M_Name(archive) == nullptr ? "" : ": ", entry->name);
    Reader_Seek(&archive->reader, 0);
    READER whole =
        Reader_Slice(&archive->reader, Reader_Size(&archive->reader));
    uint8_t *const data = Allocator_Alloc(archive->allocator, entry->size);
    const RESULT result = archive->format->read_entry(
        &whole, archive->format->context, entry->data, data, entry->size);
    if (!IS_OK(result)) {
        Allocator_Free(archive->allocator, data, entry->size);
        const char *const name = M_Name(archive);
        return name == nullptr
            ? Result_Prefix(result, "%s", entry->name)
            : Result_Prefix(result, "%s: %s", name, entry->name);
    }
    *out = data;
    return OK;
}

VFS_SOURCE *Archive_ToSource(ARCHIVE *const archive, const char *const root)
{
    archive->root = Str_Dup(root);
    archive->base.funcs = &m_SourceFuncs;
    const char *const name = M_Name(archive);
    archive->base.name = name == nullptr ? "archive" : name;
    if (archive->format->lookup == ARCHIVE_LOOKUP_PATH) {
        for (int32_t i = 0; i < archive->table.entries.count; i++) {
            const ARCHIVE_ENTRY *const entry = &archive->table.entries.items[i];
            const char *const source_name = M_SourceName(archive, entry);
            if (source_name == nullptr) {
                continue;
            }
            char *const path = Str_Dup(source_name);
            M_FoldAscii(path);
            HashMap_Put(&archive->by_source_path, path, i);
            Mem_Free(path);
        }
    }
    return &archive->base;
}
