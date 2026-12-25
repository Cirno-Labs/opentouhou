#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/vfs/types.h"

// Creates a VFS, mounts sources into it, and opens, writes, removes and
// lists files through it.

// Runs on every file a VFS_IN_MEMORY open returns, before the caller sees
// it, and may replace what the READER holds. A file opened as VFS_STREAM
// never goes through the hook, because the hook needs the whole file in
// memory. A hook that fails closes the READER and fails the open.
typedef RESULT (*VFS_HOOK)(void *context, const char *path, READER *file);

// Prepares an empty VFS: nothing is mounted, and no file is found until
// something is.
VFS *Vfs_Create(const ALLOCATOR *allocator);

// Closes every mounted source and releases the VFS.
void Vfs_Destroy(VFS *vfs);

// Mounts source over the paths below mount_at, a normalized directory
// path, or "" for every path, at priority. The VFS takes ownership:
// Vfs_Destroy, and nothing else, closes it. A lookup, a list or a write
// considers only the sources whose mount point covers the path, and passes
// each the path below its mount point. A lookup goes to the
// highest-priority source that has the file; between sources mounted at the
// same priority, the one mounted later wins.
void Vfs_MountSource(
    VFS *vfs, const char *mount_at, VFS_SOURCE *source, int32_t priority);

// Mounts the directory at path, as Vfs_MountSource does, under the name
// path. Lookups ignore the case of ASCII letters, also on a case-sensitive
// file system. A read-only directory is read once, here; a writable one at
// each lookup, list and write. A writable directory takes writes, creating
// or replacing files and the directories that lead to them, each part
// spelled as the disk has it in any case, else as the path gives it. Reports
// failure when path is not a directory.
RESULT Vfs_MountDir(
    VFS *vfs, const char *mount_at, const char *path, int32_t priority,
    bool writable);

// Hides path from Vfs_Exists, Vfs_Open, Vfs_OpenEach and Vfs_List in every
// source mounted at priority or below, whether mounted before or after; a
// higher-priority source that has the file still serves it. Writes and
// removals ignore it. Does nothing for a path that Vfs_Open rejects.
void Vfs_Hide(VFS *vfs, const char *path, int32_t priority);

// Returns whether a lookup for path would find a file.
bool Vfs_Exists(const VFS *vfs, const char *path);

// Opens path from the highest-priority mounted source that has it, in mode.
// A path that no mounted source has is a FAIL naming the path, both as
// given and normalized, and every source that was searched.
//
// '\\' is read as '/', ASCII letters are read without regard to case, and
// repeated or leading '/' are ignored, so "Data\\Title00.jpg" and
// "data/title00.jpg" name the same file. A path with a ".." component, or an
// absolute path such as "C:/windows", is a FAIL: a game path never escapes
// a mounted directory.
RESULT Vfs_Open(VFS *vfs, const char *path, VFS_MODE mode, READER *out);

// Opens path in every mounted source that has it, from the lowest priority
// up (between equal priorities, in mount order), as Vfs_Open does in mode,
// and passes each file to visit with the source's name. The READER is
// closed after visit returns. A source with several copies of path
// (open_each) passes each of them, from its lowest up, without the hook of
// Vfs_SetHook. A path that no source has visits nothing and
// succeeds; the first failure, of an open or of visit, stops and is
// returned.
RESULT Vfs_OpenEach(
    VFS *vfs, const char *path, VFS_MODE mode,
    RESULT (*visit)(void *user, const char *source_name, READER *file),
    void *user);

// Writes size bytes of data as the file at path in the highest-priority
// writable source that covers it. Reports failure when no source does.
RESULT Vfs_Write(VFS *vfs, const char *path, const void *data, size_t size);

// Removes the file name, without directories, from the writable root source
// that Vfs_Write would write it to; an absent file succeeds.
RESULT Vfs_Remove(VFS *vfs, const char *name);

// Visits the name of each file directly below dir that a lookup would
// find, once, spelled as the highest-priority source that has it spells it,
// in byte order of those names. "" lists the root.
void Vfs_List(
    const VFS *vfs, const char *dir,
    void (*visit)(void *user, const char *name), void *user);

// Sets the hook that every VFS_IN_MEMORY open runs through, along with the
// context it receives. A vfs starts with no hook. Setting it again replaces
// both the hook and the context; there is one hook, not a list.
void Vfs_SetHook(VFS *vfs, VFS_HOOK hook, void *context);
