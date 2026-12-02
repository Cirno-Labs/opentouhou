th04_lib = static_library(
  'th04_lib',
  'settings.c',
  'session.c',
  'random.c',
  'input.c',
  'wait.c',
  'hooks.c',
  'assets/data.c',
  'assets/pictures.c',
  'assets/sprites.c',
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
    'fonts': [],
    'link_with': [th04_main_lib, th04_lib],
  },
}
