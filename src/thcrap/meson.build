# The thcrap mod loader: thcrap patches as the mods of a game.

# The games whose web pages offer the English patch.
mods_games = ['th06', 'th07', 'th08', 'th09', 'th10']

# The games that the adapter has a table for (game/<id>.c).
thcrap_games = ['th01', 'th02', 'th03', 'th04', 'th05'] + mods_games

if build_games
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
    'game.c',
    mods_game_sources,
    'mods.c',
    'overlay.c',
    implicit_include_directories: false,
    dependencies: [core_dep],
    link_with: [
      patches_stack_lib, thcrap_script_diff_lib, stg_msg_lib, stg_anm_image_lib,
    ],
  )
endif
