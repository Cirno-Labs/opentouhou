# The patches of the games: installing and updating them from the patch
# server, choosing which load, and stacking their files over a game's own
# data. The folder that holds the patches of every game is named here, for
# the manager and for the web page of a game.
mods_dir = 'patches'

# The manager and the selection need core/base, core/hash, core/io,
# core/ini, core/json and core/os, so that othpatch can link them without
# core/vfs.
patches_lib = static_library(
  'patches',
  'catalog.c',
  'fetch.c',
  'format.c',
  'language.c',
  'manager.c',
  'select.c',
  'update.c',
  implicit_include_directories: false,
  c_args: ['-DPATCH_DIR_NAME="' + mods_dir + '"'],
  link_with: [core_hash_lib, core_ini_lib, core_os_lib],
  dependencies: [sdl3],
)

if build_games
  # The stack needs core/base, core/io, core/vfs, core/json and core/text.
  patches_stack_lib = static_library(
    'patches_stack',
    'stack.c',
    'strings.c',
    implicit_include_directories: false,
    link_with: [patches_lib, core_text_lib],
    dependencies: [sdl3],
  )
endif
