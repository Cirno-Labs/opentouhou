# The tests of the patches: their format, the manager, the selection and
# the mods that they give a game.
# The tests of the manager read patch servers from their own directories
# with a fetch function that reads files. The manager allocates
# its arena with malloc, which MALLOC_PERTURB_ would fill byte by byte, so
# the tests turn it off.
foreach part : ['catalog', 'format', 'language', 'manager', 'select', 'update']
  test(
    'patches/' + part,
    executable(
      'test_patch_' + part,
      'test_' + part + '.c',
      implicit_include_directories: false,
      link_with: [
        patches_lib, zip_builder_lib, core_archive_lib, core_ini_lib,
        core_json_lib, core_io_lib, core_hash_lib, core_base_lib,
      ],
      dependencies: [sdl3],
    ),
    env: {
      'TEST_DIR': tests_tmp / 'patch_' + part,
      'MALLOC_PERTURB_': '0',
    },
    suite: 'unit',
  )
endforeach

# Opens the patches of a mods folder in the test directory as a game's
# mods.
test(
  'patches/mods',
  executable(
    'test_patch_mods',
    'test_mods.c',
    implicit_include_directories: false,
    link_with: [test_lib, mods_lib],
    dependencies: [core_dep, sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'patch_mods'},
  suite: 'unit',
)
