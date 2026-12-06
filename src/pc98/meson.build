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
  'pmd/chip.c',
  'pmd/sequence.c',
  'pmd/fm.c',
  'pmd/ssg.c',
  'pmd/drums.c',
  'pmd/rhythm.c',
  'pmd/part.c',
  'pmd/effect.c',
  'pmd/registers.c',
  'pmd/lfo.c',
  'pmd/pitch.c',
  'opna.c',
  'vsync.c',
  'zun/bfnt.c',
  'zun/logo1.c',
  'zun/master_rng.c',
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

# The game modules that th02 and th03 share. th01 keeps its own modules
# of these names, so it does not link this.
pc98_game_lib = static_library(
  'pc98_game',
  'zun/menu.c',
  'zun/palette.c',
  'zun/random.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)
