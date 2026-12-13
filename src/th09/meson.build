th09_lib = static_library(
  'th09_lib',
  'anm/draw.c',
  'anm/text.c',
  'anm/texture.c',
  'anm/vm.c',
  'ascii.c',
  'buttons.c',
  'data.c',
  'effect_pool.c',
  'engine_config.c',
  'game.c',
  'game_time.c',
  'menu.c',
  'player/character.c',
  'player/human.c',
  'player/shot_type.c',
  'player/shots.c',
  'playfield.c',
  'progress.c',
  'replay.c',
  'saves.c',
  'scene.c',
  'scenes/gameplay.c',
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
    stg_engine_text_lib,
    stg_lzss_lib,
    stg_note_lib,
    stg_pbgz_lib,
    stg_random_lib,
    stg_replay_files_lib,
    stg_scene_strategy_lib,
    stg_sse_lib,
    stg_text_font_lib,
    stg_timer_lib,
    stg_wave_lib,
    core_scene_lib,
  ],
)

# Rewritten on every build; the compile reruns only when the version
# changed.
th09_version = custom_target(
  'th09_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th09', '@OUTPUT@'],
  build_always_stale: true,
)

th09_main_lib = static_library(
  'th09_main',
  'main.c',
  th09_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_random_lib,
  ],
)

games += {
  'th09': {
    'sources': [files('entry.c')],
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'link_with': [th09_main_lib, th09_lib],
  },
}
