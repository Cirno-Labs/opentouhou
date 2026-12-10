th05_lib = static_library(
  'th05_lib',
  'audio.c',
  'background.c',
  'beeper.c',
  'input.c',
  'wait.c',
  'high_scores.c',
  'main_menu.c',
  'settings.c',
  'session.c',
  'display/draw.c',
  'display/text.c',
  'scenes/opening.c',
  'display/video.c',
  'assets/loaders/data.c',
  'assets/loaders/font_assets.c',
  'assets/loaders/main_menu.c',
  'assets/loaders/opening.c',
  'assets/loaders/saves.c',
  'assets/loaders/scripts.c',
  'assets/loaders/sprite_assets.c',
  'assets/loaders/setup.c',
  'assets/loaders/title.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_pmd_lib,
    pc98_scene_strategy_lib,
    pc98_zun_bfnt_lib,
    pc98_zun_logo2_lib,
    pc98_zun_math16_lib,
    pc98_zun_menu_lib,
    pc98_zun_palette_lib,
    pc98_vsync_lib,
    pc98_zun_pf_lib,
    pc98_zun_pi_lib,
    pc98_zun_random_lib,
    core_scene_lib,
  ],
)

th05_version = custom_target(
  'th05_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th05', '@OUTPUT@'],
  build_always_stale: true,
)

th05_main_lib = static_library(
  'th05_main',
  'program.c',
  'scene.c',
  th05_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_present_lib,
    pc98_scene_strategy_lib,
    pc98_zun_menu_lib,
    pc98_zun_palette_lib,
    pc98_zun_random_lib,
    core_scene_lib,
  ],
)

games += {
  'th05': {
    'sources': [files('entry.c')],
    'hdi': true,
    'fonts': [
      'fonts/shnmk16.bdf',
      'fonts/shnm8x16r.bdf',
    ],
    'link_with': [th05_main_lib, th05_lib],
  },
}
