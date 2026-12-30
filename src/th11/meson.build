th11_lib = static_library(
  'th11_lib',
  'anm/draw.c',
  'anm/file.c',
  'anm/lists.c',
  'anm/text.c',
  'anm/vm.c',
  'anm/texture.c',
  'ascii.c',
  'buttons.c',
  'chain.c',
  'data.c',
  'd3dx.c',
  'enemy/ecl/file.c',
  'frame_timer.c',
  'game.c',
  'hint.c',
  'loading.c',
  'menu.c',
  'game_time.c',
  'random.c',
  'render.c',
  'replay.c',
  'saves.c',
  'progress.c',
  'settings.c',
  'screen_effect.c',
  'sound.c',
  'scene_strategy.c',
  'scene.c',
  'scenes/title.c',
  'scenes/select.c',
  'scenes/music_room.c',
  'scenes/scores.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_tha1_lib,
    stg_crypt_lib,
    stg_lzss_lib,
    stg_angle_lib,
    stg_sse_lib,
    stg_text_font_lib,
    stg_wave_lib,
    stg_replay_files_lib,
    core_scene_lib,
  ],
)

th11_version = custom_target(
  'th11_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th11', '@OUTPUT@'],
  build_always_stale: true,
)

th11_main_lib = static_library(
  'th11_main',
  'main.c',
  th11_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
)

games += {
  'th11': {
    'sources': [files('entry.c')],
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'link_with': [th11_main_lib, th11_lib],
  },
}
