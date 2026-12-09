subdir('opna')

pc98_lib = static_library(
  'pc98',
  'mdrv/chip.c',
  'mdrv/driver.c',
  'mdrv/sequence.c',
  'mdrv/voice.c',
  'mdrv/data.c',
  'pmd/driver.c',
  'pmd/data.c',
  'pmd/output.c',
  'pmd/board.c',
  'pmd/chip.c',
  'pmd/sequence.c',
  'pmd/fm.c',
  'pmd/ssg.c',
  'pmd/ssg_effect.c',
  'pmd/rhythm.c',
  'pmd/part.c',
  'pmd/effect.c',
  'pmd/registers.c',
  'pmd/lfo.c',
  'pmd/pitch.c',
  'dc_filter.c',
  'opna.c',
  'present.c',
  'vsync.c',
  'zun/bfnt.c',
  'zun/math16.c',
  'zun/pf.c',
  'zun/pi.c',
  'zun/sprite_sheet.c',
  implicit_include_directories: false,
  dependencies: [core_dep, opna_dep],
)
pc98_dep = declare_dependency(
  link_with: pc98_lib,
  dependencies: [core_dep, opna_dep],
)

pc98_scene_strategy_lib = static_library(
  'pc98_scene_strategy',
  'scene_strategy.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

# The game modules that the games share.
pc98_game_lib = static_library(
  'pc98_game',
  'zun/logo1.c',
  'zun/logo2.c',
  'zun/menu.c',
  'zun/palette.c',
  'zun/random.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)
