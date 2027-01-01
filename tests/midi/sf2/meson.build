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

test(
  'midi/sf2/voice',
  executable(
    'test_sf2_voice',
    'test_voice.c',
    implicit_include_directories: false,
    link_with: [midi_lib, core_base_lib],
    dependencies: [sdl3, cc_libm],
  ),
  suite: 'unit',
)

test(
  'midi/sf2/effects',
  executable(
    'test_sf2_effects',
    'test_effects.c',
    implicit_include_directories: false,
    link_with: [midi_lib, core_base_lib],
    dependencies: [sdl3, cc_libm],
  ),
  suite: 'unit',
)

test(
  'midi/sf2/synth',
  executable(
    'test_sf2_synth',
    'test_synth.c',
    'builder.c',
    implicit_include_directories: false,
    link_with: [midi_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3, cc_libm],
  ),
  suite: 'unit',
)
