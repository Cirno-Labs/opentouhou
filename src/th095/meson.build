th095_lib = static_library(
  'th095_lib',
  'anm/draw.c',
  'anm/file.c',
  'anm/lists.c',
  'anm/text.c',
  'anm/texture.c',
  'anm/vm.c',
  'ascii.c',
  'bullet_pool.c',
  'buttons.c',
  'data.c',
  'enemy/ecl/anm.c',
  'enemy/ecl/file.c',
  'enemy/ecl/lasers.c',
  'enemy/ecl/move.c',
  'enemy/ecl/patterns.c',
  'enemy/ecl/self.c',
  'enemy/ecl/shots.c',
  'enemy/ecl/spawn.c',
  'enemy/ecl/vars.c',
  'enemy/ecl/vm.c',
  'enemy/ecl/world.c',
  'enemy/pool.c',
  'engine_config.c',
  'frame_timer.c',
  'game.c',
  'game_time.c',
  'gui.c',
  'item_pool.c',
  'laser_pool.c',
  'loading.c',
  'menu.c',
  'photo/print.c',
  'photo/score.c',
  'player/camera.c',
  'player/character.c',
  'progress.c',
  'render.c',
  'replay.c',
  'replay_save.c',
  'result_menu.c',
  'saves.c',
  'scene.c',
  'scenes/gameplay.c',
  'scenes/help.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/pause.c',
  'scenes/replays.c',
  'scenes/result.c',
  'scenes/select.c',
  'scenes/title.c',
  'screen_effect.c',
  'session.c',
  'settings.c',
  'sound.c',
  'spell_card.c',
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
    stg_random_lib,
    stg_replay_files_lib,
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
th095_version = custom_target(
  'th095_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th095', '@OUTPUT@'],
  build_always_stale: true,
)

th095_main_lib = static_library(
  'th095_main',
  'main.c',
  th095_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_random_lib,
  ],
)

th095_sources = [files('entry.c')]
if host_machine.system() == 'windows'
  th095_sources += import('windows').compile_resources(
    'th095.rc',
    args: ['--include-dir', meson.current_build_dir()],
    depends: th095_version,
  )
endif

games += {
  'th095': {
    'sources': th095_sources,
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'link_with': [th095_main_lib, th095_lib],
  },
}
