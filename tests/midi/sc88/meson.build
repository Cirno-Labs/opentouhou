test(
  'midi/sc88/h8500',
  executable(
    'test_sc88_h8500',
    'test_h8500.c',
    implicit_include_directories: false,
    link_with: [midi_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)

test(
  'midi/sc88/board',
  executable(
    'test_sc88_board',
    'test_board.c',
    implicit_include_directories: false,
    link_with: [
      midi_lib, core_vfs_lib, core_io_lib, core_hash_lib, core_base_lib,
    ],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)
