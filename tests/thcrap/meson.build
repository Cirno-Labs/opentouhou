# The tests of the thcrap mod loader: its script jdiffs, and the mods it
# gives a game.
test(
  'thcrap/script_diff',
  executable(
    'test_script_diff',
    'test_script_diff.c',
    implicit_include_directories: false,
    link_with: [thcrap_script_diff_lib, core_json_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'thcrap_script_diff'},
  suite: 'unit',
)

test(
  'thcrap/game_files',
  executable(
    'test_game_files',
    'test_game_files.c',
    implicit_include_directories: false,
    link_with: [test_lib, mods_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)

test(
  'thcrap/anm_image',
  executable(
    'test_anm_image',
    'test_anm_image.c',
    implicit_include_directories: false,
    link_with: [test_lib, mods_lib],
    dependencies: [core_dep, sdl3],
  ),
  suite: 'unit',
)

# Opens the mods of the games' own tables over a game folder in the test
# directory.
test(
  'thcrap/mods',
  executable(
    'test_mods',
    'test_mods.c',
    implicit_include_directories: false,
    link_with: [test_lib, mods_lib],
    dependencies: [core_dep, sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'thcrap_mods'},
  suite: 'unit',
)

# Checks the string names of each game's table against the STRING ids of
# the game's strings.h.
thcrap_game_tables = {
  'th06': 'g_ThcrapGameTh06',
  'th07': 'g_ThcrapGameTh07',
  'th08': 'g_ThcrapGameTh08',
  'th09': 'g_ThcrapGameTh09',
  'th10': 'g_ThcrapGameTh10',
}
foreach game, table : thcrap_game_tables
  test(
    'thcrap/game_strings/' + game,
    executable(
      'test_game_strings_' + game,
      'test_game_strings.c',
      c_args: [
        '-DTEST_STRINGS_HEADER="' + game + '/strings.h"',
        '-DTEST_GAME=' + table,
      ],
      implicit_include_directories: false,
      link_with: [test_lib, mods_lib],
      dependencies: [core_dep, sdl3],
    ),
    suite: 'unit',
  )
endforeach
