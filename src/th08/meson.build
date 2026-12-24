# The game's text: strings.h names each string, and strings.c reads them
# from opentouhou/strings.txt, which the game carries as a built-in file.
th08_strings = custom_target(
  'th08_strings',
  input: 'strings.txt',
  output: [
    'strings.h',
    'strings.c',
  ],
  command: [python3, strings_code, 'th08', '@INPUT@', '@OUTPUT0@', '@OUTPUT1@'],
)

th08_lib = static_library(
  'th08_lib',
  th08_strings,
  'anm/draw.c',
  'anm/text.c',
  'anm/texture.c',
  'anm/vm.c',
  'bomb.c',
  'bomb/alice.c',
  'bomb/dissolve.c',
  'bomb/marisa.c',
  'bomb/reimu.c',
  'bomb/remilia.c',
  'bomb/sakuya.c',
  'bomb/youmu.c',
  'bomb/yukari.c',
  'bomb/yuyuko.c',
  'bullet_pool.c',
  'ascii.c',
  'buttons.c',
  'data.c',
  'effect_pool.c',
  'enemy/ecl/file.c',
  'enemy/ecl/move.c',
  'enemy/ecl/patterns.c',
  'enemy/ecl/self.c',
  'enemy/ecl/shots.c',
  'enemy/ecl/vars.c',
  'enemy/ecl/vm.c',
  'enemy/ecl/world.c',
  'enemy/pool.c',
  'game.c',
  'game_time.c',
  'gui/draw.c',
  'gui/state.c',
  'item_pool.c',
  'loading.c',
  'engine_config.c',
  'menu.c',
  'player/character.c',
  'player/shot_type.c',
  'player/shots.c',
  'playfield.c',
  'progress.c',
  'replay.c',
  'saves.c',
  'scene.c',
  'scenes/bonus.c',
  'scenes/ending.c',
  'scenes/game_over.c',
  'scenes/gameplay.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/pause.c',
  'scenes/scores/draw.c',
  'scenes/scores/state.c',
  'scenes/select.c',
  'scenes/spell_select.c',
  'scenes/title.c',
  'screen_effect.c',
  'session.c',
  'settings.c',
  'sound.c',
  'spell_card.c',
  'stage.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_angle_lib,
    stg_chain_lib,
    stg_crypt_lib,
    stg_engine_text_lib,
    stg_lzss_lib,
    stg_msg_lib,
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
th08_version = custom_target(
  'th08_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th08', '@OUTPUT@'],
  build_always_stale: true,
)

th08_main_lib = static_library(
  'th08_main',
  'main.c',
  th08_strings[0],
  th08_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_note_lib,
    stg_random_lib,
  ],
)

th08_sources = [files('entry.c')]
if host_machine.system() == 'windows'
  th08_sources += import('windows').compile_resources(
    'th08.rc',
    args: ['--include-dir', meson.current_build_dir(),
           '--include-dir', meson.project_source_root() / 'tools/packaging/th08'],
    depends: th08_version,
    depend_files: files('../../tools/packaging/th08/icon.ico'),
  )
endif

games += {
  'th08': {
    'sources': th08_sources,
    'title': '東方永夜抄',
    'title_en': 'Touhou 08',
    'subtitle_en': 'Imperishable Night',
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'strings': files('strings.txt'),
    'link_with': [th08_main_lib, th08_lib],
  },
}
