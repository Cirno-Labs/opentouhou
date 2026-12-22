th10_lib = static_library(
  'th10_lib',
  'buttons.c',
  'data.c',
  'game.c',
  'game_time.c',
  'settings.c',
  'strings.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_chain_lib,
    stg_tha1_lib,
  ],
)

# Rewritten on every build; the compile reruns only when the version
# changed.
th10_version = custom_target(
  'th10_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th10', '@OUTPUT@'],
  build_always_stale: true,
)

th10_main_lib = static_library(
  'th10_main',
  'main.c',
  th10_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_random_lib,
  ],
)

games += {
  'th10': {
    'sources': [files('entry.c')],
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'link_with': [th10_main_lib, th10_lib],
  },
}
