th10_lib = static_library(
  'th10_lib',
  'anm/draw.c',
  'anm/file.c',
  'anm/lists.c',
  'anm/text.c',
  'anm/texture.c',
  'anm/vm.c',
  'ascii.c',
  'buttons.c',
  'data.c',
  'effect_pool.c',
  'enemy/ecl/anm.c',
  'enemy/ecl/file.c',
  'enemy/ecl/move.c',
  'enemy/ecl/self.c',
  'enemy/ecl/spawn.c',
  'enemy/ecl/vars.c',
  'enemy/ecl/vm.c',
  'enemy/pool.c',
  'frame_timer.c',
  'game.c',
  'game_time.c',
  'loading.c',
  'menu.c',
  'progress.c',
  'render.c',
  'replay.c',
  'saves.c',
  'scene.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/replays.c',
  'scenes/scores.c',
  'scenes/select.c',
  'scenes/title.c',
  'screen_effect.c',
  'session.c',
  'settings.c',
  'sound.c',
  'stage.c',
  'strings.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_angle_lib,
    stg_chain_lib,
    stg_crypt_lib,
    stg_lzss_lib,
    stg_random_lib,
    stg_scene_strategy_lib,
    stg_sse_lib,
    stg_text_font_lib,
    stg_tha1_lib,
    stg_wave_lib,
    core_scene_lib,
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
