# The thcrap mod loader: thcrap patches as the mods of a game. The folder
# that holds the patches of every game is named here, for thcrap/patch and
# for the web page of a game.
mods_dir = 'patches'

# The games whose web pages offer the English patch.
mods_games = ['th06', 'th07', 'th08', 'th09', 'th10']

# The games that the adapter has a table for (game/<id>.c).
thcrap_games = ['th01', 'th02', 'th03', 'th04', 'th05'] + mods_games

# thcrap/patch's selection and manager need core/base, core/hash, core/io,
# core/ini, core/json and core/os, so that othpatch can link them without
# core/vfs.
thcrap_patch_select_lib = static_library(
  'thcrap_patch_select',
  'patch/fetch.c',
  'patch/language.c',
  'patch/manager.c',
  'patch/repo.c',
  'patch/select.c',
  'patch/update.c',
  implicit_include_directories: false,
  c_args: ['-DPATCH_DIR_NAME="' + mods_dir + '"'],
  link_with: [core_ini_lib, core_os_lib],
  dependencies: [sdl3],
)

if build_games
  # thcrap/patch's stack needs core/base, core/io, core/vfs, core/json and
  # core/text.
  thcrap_patch_lib = static_library(
    'thcrap_patch',
    'patch/stack.c',
    'patch/strings.c',
    implicit_include_directories: false,
    link_with: [thcrap_patch_select_lib, core_text_lib],
    dependencies: [sdl3],
  )

  thcrap_script_diff_lib = static_library(
    'thcrap_script_diff',
    'script_diff.c',
    'msg09.c',
    implicit_include_directories: false,
    dependencies: [core_dep],
    link_with: [stg_msg_lib],
  )

  # Defines Mods_Open and Mods_GetDir of core/mods.h. Every game executable
  # links it.
  mods_game_sources = []
  foreach id : thcrap_games
    mods_game_sources += 'game' / id + '.c'
  endforeach
  mods_lib = static_library(
    'mods',
    'anm_image.c',
    'game.c',
    mods_game_sources,
    'mods.c',
    implicit_include_directories: false,
    dependencies: [core_dep],
    link_with: [thcrap_patch_lib, thcrap_script_diff_lib, stg_msg_lib],
  )
endif
