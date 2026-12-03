th04_lib = static_library(
  'th04_lib',
  'settings.c',
  'session.c',
  'random.c',
  'input.c',
  'wait.c',
  'hooks.c',
  'background.c',
  'effects.c',
  'transition.c',
  'beeper.c',
  'audio.c',
  'saves.c',
  'sparks.c',
  'display/draw.c',
  'display/text.c',
  'display/patterns.c',
  'display/video.c',
  'display/palette.c',
  'display/present.c',
  'assets/data.c',
  'assets/pictures.c',
  'assets/sprites.c',
  'assets/scripts.c',
  'assets/fonts.c',
  'point_numbers.c',
  'performance.c',
  'hud.c',
  'score.c',
  'screens/title.c',
  'screens/logo.c',
  'screens/setup.c',
  'screens/main_menu.c',
  'screens/opening.c',
  'screens/selection.c',
  'screens/scores.c',
  'screens/music_room.c',
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
  link_with: [shell_scene_lib],
)

th04_version = custom_target(
  'th04_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th04', '@OUTPUT@'],
  build_always_stale: true,
)

th04_main_lib = static_library(
  'th04_main', 'program.c', th04_version,
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
)

games += {
  'th04': {
    'sources': [files('entry.c')],
    'fonts': ['fonts/shnmk16.bdf',
    'fonts/shnm8x16r.bdf'],
    'link_with': [th04_main_lib, th04_lib],
  },
}
