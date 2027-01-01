# Each test links the library of the module it checks.
pc98_tests = {
  'mdrv_data': pc98_mdrv_lib,
  'mdrv': pc98_mdrv_lib,
  'pmd': pc98_pmd_lib,
  'pmd_commands': pc98_pmd_lib,
  'opna': pc98_opna_lib,
  'vsync': pc98_vsync_lib,
  'math16': pc98_zun_math16_lib,
  'bfnt': pc98_zun_bfnt_lib,
  'glyphs': pc98_zun_glyphs_lib,
  'pf': pc98_zun_pf_lib,
  'pi': pc98_zun_pi_lib,
  'translator_bfnt': pc98_translator_lib,
  'translator_cdg': pc98_translator_lib,
  'translator_image': pc98_translator_lib,
  'translator_pi': pc98_translator_lib,
  'translator_sheet': pc98_translator_lib,
  'sprite_sheet': pc98_zun_sprite_sheet_lib,
  'pmd_data': pc98_pmd_lib,
  'pmd_effect': pc98_pmd_lib,
  'pmd_effect_stream': pc98_pmd_lib,
  'pmd_fm': pc98_pmd_lib,
  'pmd_lfo': pc98_pmd_lib,
  'pmd_part': pc98_pmd_lib,
  'pmd_pitch': pc98_pmd_lib,
  'pmd_ssg': pc98_pmd_lib,
  'pmd_ssg_effect': pc98_pmd_lib,
  'pmd_sequence': pc98_pmd_lib,
}
foreach part, part_lib : pc98_tests
  test(
    'pc98/' + part,
    executable(
      'test_pc98_' + part,
      'test_pc98_' + part + '.c',
      implicit_include_directories: false,
      link_with: [test_lib, test_image_edit_lib, part_lib],
      dependencies: [core_dep, test_deps]
        + (part in ['mdrv_data', 'sprite_sheet', 'pmd_data'] ? [sdl3] : []),
    ),
    suite: 'unit',
    env: {'TEST_DIR': tests_tmp / 'pc98' / part},
  )
endforeach
# The MIDI override plays the song that the test writes into its
# directory on a fake synth.
test(
  'pc98/midi_override',
  executable(
    'test_pc98_midi_override',
    'test_pc98_midi_override.c',
    '../midi/fakes/synth.c',
    objects: test_audio_backend_fake,
    implicit_include_directories: false,
    link_with: [
      test_lib, pc98_midi_override_lib, midi_lib, core_audio_lib, core_vfs_lib,
      core_io_lib, core_base_lib,
    ],
    dependencies: [test_deps],
  ),
  env: {'TEST_DIR': tests_tmp / 'pc98_midi_override'},
  suite: 'unit',
)

test(
  'pc98/mdrv_malformed',
  python,
  args: [
    expect_fatal,
    'Invalid MDRV opcode d0 at 0',
    executable(
      'test_pc98_mdrv_malformed',
      'test_pc98_mdrv_malformed.c',
      implicit_include_directories: false,
      link_with: pc98_mdrv_lib,
      dependencies: [core_dep, sdl3],
    ),
  ],
  suite: 'unit',
)
pc98_game_tests = {
  'logo1': [pc98_zun_logo1_lib],
  'logo2': [pc98_zun_logo2_lib, pc98_zun_random_lib],
  'menu': [pc98_zun_menu_lib],
  'palette': [pc98_zun_palette_lib],
  'random': [pc98_zun_random_lib],
}
foreach part, part_libs : pc98_game_tests
  test(
    'pc98/' + part,
    executable(
      'test_pc98_' + part,
      'test_pc98_' + part + '.c',
      implicit_include_directories: false,
      link_with: [test_lib] + part_libs,
      dependencies: [core_dep, test_deps],
    ),
    suite: 'unit',
    env: {'TEST_DIR': tests_tmp / 'pc98' / part},
  )
endforeach
test(
  'pc98/present',
  executable(
    'test_pc98_present',
    'test_pc98_present.c',
    '../gfx_recorder.c',
    implicit_include_directories: false,
    link_with: [test_lib, pc98_present_lib],
    dependencies: [core_dep, test_deps, sdl3],
  ),
  suite: 'unit',
)
test(
  'pc98/scene_strategy',
  executable(
    'test_pc98_scene_strategy',
    'test_pc98_scene_strategy.c',
    implicit_include_directories: false,
    link_with: [test_lib, pc98_scene_strategy_lib],
    dependencies: [core_dep, test_deps],
  ),
  suite: 'unit',
)
