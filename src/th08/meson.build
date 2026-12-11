th08_lib = static_library(
  'th08_lib',
  'anm/draw.c',
  'anm/text.c',
  'anm/texture.c',
  'anm/vm.c',
  'bomb.c',
  'bullet_pool.c',
  'ascii.c',
  'buttons.c',
  'data.c',
  'effect_pool.c',
  'game.c',
  'game_time.c',
  'gui/draw.c',
  'gui/state.c',
  'item_pool.c',
  'menu.c',
  'player/character.c',
  'player/shot_type.c',
  'player/shots.c',
  'playfield.c',
  'progress.c',
  'replay.c',
  'saves.c',
  'scene.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/select.c',
  'scenes/spell_select.c',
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
    stg_msg_lib,
    stg_note_lib,
    stg_pbgz_lib,
    stg_random_lib,
    stg_replay_files_lib,
    stg_scene_strategy_lib,
    stg_timer_lib,
    stg_translation_lib,
    stg_wave_lib,
    core_scene_lib,
  ],
)

# Rewritten on every build; the compile reruns only when the version
# changed.
th08_version = custom_target(
  'th08_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th08', '@OUTPUT@'],
  build_always_stale: true,
)

th08_main_lib = static_library(
  'th08_main',
  'main.c',
  th08_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_random_lib,
    stg_translation_lib,
  ],
)

games += {
  'th08': {
    'sources': [files('entry.c')],
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'link_with': [th08_main_lib, th08_lib],
  },
}
