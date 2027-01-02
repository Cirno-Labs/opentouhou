# The patches of the games: installing and updating them from the patch
# server, choosing which load, and laying their files over a game's own
# data. The folder that holds the patches of every game is named here, for
# the manager and for the web page of a game.
mods_dir = 'patches'

# The manager and the selection need core/archive, core/base, core/io,
# core/ini and core/os, so that othpatch can link them without core/vfs.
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
  link_with: [core_archive_lib, core_hash_lib, core_ini_lib, core_os_lib],
  dependencies: [sdl3],
)

# The games whose web pages offer the English patch.
mods_games = ['th01', 'th02', 'th03', 'th04', 'th05', 'th06', 'th07', 'th08', 'th09', 'th095', 'th10', 'th11']
# Of those, the games whose English is the Touhou Patch Center's.
thpatch_games = ['th06', 'th07', 'th08', 'th09', 'th095', 'th10', 'th11']

if build_games
  # Defines core/mods.h, the patches as the mods of a game. Every game
  # executable links it.
  mods_lib = static_library(
    'mods',
    'mods.c',
    'overlay.c',
    implicit_include_directories: false,
    dependencies: [core_dep],
    link_with: [patches_lib, stg_translator_lib, stg_anm_image_lib],
  )
endif
