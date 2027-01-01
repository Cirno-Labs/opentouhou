test(
  'midi/sf2/bank',
  executable(
    'test_sf2_bank',
    'test_bank.c',
    'builder.c',
    implicit_include_directories: false,
    link_with: [midi_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  suite: 'unit',
)
