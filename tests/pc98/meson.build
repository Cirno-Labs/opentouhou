foreach part : [
  'mdrv_data',
  'mdrv',
  'pmd',
  'pmd_commands',
  'opna',
  'vsync',
  'math16',
  'bfnt',
  'pf',
  'pi',
  'sprite_sheet',
  'pmd_data',
  'pmd_effect',
  'pmd_effect_stream',
  'pmd_fm',
  'pmd_lfo',
  'pmd_part',
  'pmd_pitch',
  'pmd_ssg',
  'pmd_ssg_effect',
  'pmd_sequence',
]
  test(
    'pc98/' + part,
    executable(
      'test_pc98_' + part,
      'test_pc98_' + part + '.c',
      implicit_include_directories: false,
      link_with: test_lib,
      dependencies: [pc98_dep, test_deps]
        + (part in ['mdrv_data', 'sprite_sheet', 'pmd_data'] ? [sdl3] : []),
    ),
    suite: 'unit',
    env: {'TEST_DIR': tests_tmp / 'pc98' / part},
  )
endforeach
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
      dependencies: [pc98_dep, sdl3],
    ),
  ],
  suite: 'unit',
)
foreach part : ['logo1', 'logo2', 'menu', 'palette', 'random']
  test(
    'pc98/' + part,
    executable(
      'test_pc98_' + part,
      'test_pc98_' + part + '.c',
      implicit_include_directories: false,
      link_with: [test_lib, pc98_game_lib],
      dependencies: [pc98_dep, test_deps],
    ),
    suite: 'unit',
  )
endforeach
test(
  'pc98/present',
  executable(
    'test_pc98_present',
    'test_pc98_present.c',
    '../gfx_recorder.c',
    implicit_include_directories: false,
    link_with: test_lib,
    dependencies: [pc98_dep, test_deps, sdl3],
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
    dependencies: [pc98_dep, test_deps],
  ),
  suite: 'unit',
)
