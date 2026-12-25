# The tests of the patches: their format, the manager, the selection and
# the stack.
test(
  'patches/files',
  executable(
    'test_patch_files',
    'test_files.c',
    implicit_include_directories: false,
    link_with: [
      patches_stack_lib, core_json_lib, core_vfs_lib, core_io_lib, core_base_lib,
      test_json_lib,
    ],
    dependencies: [sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'patch_files'},
  suite: 'unit',
)

test(
  'patches/strings',
  executable(
    'test_patch_strings',
    'test_strings.c',
    implicit_include_directories: false,
    link_with: [
      patches_stack_lib, core_json_lib, core_vfs_lib, core_io_lib, core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'patch_strings'},
  suite: 'unit',
)

# The tests of the manager read repository networks from their own
# directories with a fetch function that reads files. The manager allocates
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
        patches_lib, core_ini_lib, core_json_lib, core_io_lib,
        core_hash_lib, core_base_lib,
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

test(
  'patches/stack',
  executable(
    'test_patch_stack',
    'test_stack.c',
    implicit_include_directories: false,
    link_with: [
      patches_stack_lib, core_json_lib, core_vfs_lib, core_io_lib, core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  env: {'TEST_DIR': tests_tmp / 'patch_stack'},
  suite: 'unit',
)

