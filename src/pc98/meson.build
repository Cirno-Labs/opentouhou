subdir('opna')

# Each module is a library of its own; a game links the ones it uses.

pc98_opna_lib = static_library(
  'pc98_opna',
  'opna.c',
  implicit_include_directories: false,
  dependencies: [core_dep, opna_dep],
  override_options: opna_override,
)

pc98_dc_filter_lib = static_library(
  'pc98_dc_filter',
  'dc_filter.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_midi_override_lib = static_library(
  'pc98_midi_override',
  'midi_override.c',
  implicit_include_directories: false,
  dependencies: [core_dep, midi_dep],
)

pc98_mdrv_lib = static_library(
  'pc98_mdrv',
  'mdrv/chip.c',
  'mdrv/driver.c',
  'mdrv/sequence.c',
  'mdrv/voice.c',
  'mdrv/data.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_opna_lib,
  ],
)

pc98_pmd_lib = static_library(
  'pc98_pmd',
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
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_dc_filter_lib,
    pc98_opna_lib,
  ],
)

pc98_present_lib = static_library(
  'pc98_present',
  'present.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_scene_strategy_lib = static_library(
  'pc98_scene_strategy',
  'scene_strategy.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_vsync_lib = static_library(
  'pc98_vsync',
  'vsync.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_translator_lib = static_library(
  'pc98_translator',
  'translator/bfnt.c',
  'translator/cdg.c',
  'translator/image.c',
  'translator/pi.c',
  'translator/sheet.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_bfnt_lib = static_library(
  'pc98_zun_bfnt',
  'zun/bfnt.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_glyphs_lib = static_library(
  'pc98_zun_glyphs',
  'zun/glyphs.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_math16_lib = static_library(
  'pc98_zun_math16',
  'zun/math16.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_menu_lib = static_library(
  'pc98_zun_menu',
  'zun/menu.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_palette_lib = static_library(
  'pc98_zun_palette',
  'zun/palette.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_pf_lib = static_library(
  'pc98_zun_pf',
  'zun/pf.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_pi_lib = static_library(
  'pc98_zun_pi',
  'zun/pi.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_random_lib = static_library(
  'pc98_zun_random',
  'zun/random.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
)

pc98_zun_sprite_sheet_lib = static_library(
  'pc98_zun_sprite_sheet',
  'zun/sprite_sheet.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: pc98_translator_lib,
)

pc98_zun_logo1_lib = static_library(
  'pc98_zun_logo1',
  'zun/logo1.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_zun_bfnt_lib,
    pc98_zun_math16_lib,
    pc98_zun_random_lib,
  ],
)

pc98_zun_logo2_lib = static_library(
  'pc98_zun_logo2',
  'zun/logo2.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_zun_bfnt_lib,
    pc98_zun_math16_lib,
    pc98_zun_pi_lib,
    pc98_zun_random_lib,
  ],
)
