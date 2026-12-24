# Everything but main.c and entry.c, so the native backend and the tests link it too.
# The Host_ calls that it makes go to the host that the program selects:
# the SDL host in the game, the native backend's in replay/harness/native.c
# and tests/host_fake.c in the tests.
# The game's text: strings.h names each string, and strings.c reads them
# from opentouhou/strings.txt, which the game carries as a built-in file.
th06_strings = custom_target(
  'th06_strings',
  input: 'strings.txt',
  output: [
    'strings.h',
    'strings.c',
  ],
  command: [python3, strings_code, 'th06', '@INPUT@', '@OUTPUT0@', '@OUTPUT1@'],
)

th06_lib = static_library(
  'th06_lib',
  th06_strings,
  'anm/vm.c',
  'anm/draw.c',
  'anm/texture.c',
  'anm/text.c',
  'ascii.c',
  'bomb.c',
  'bomb/marisa.c',
  'bomb/reimu.c',
  'bullet_pool.c',
  'buttons.c',
  'effect_pool.c',
  'enemy/ecl/vm.c',
  'enemy/ecl/file.c',
  'enemy/ecl/move.c',
  'enemy/ecl/patterns.c',
  'enemy/ecl/self.c',
  'enemy/ecl/shots.c',
  'enemy/ecl/vars.c',
  'enemy/ecl/world.c',
  'enemy/pool.c',
  'data.c',
  'game.c',
  'gui/state.c',
  'gui/draw.c',
  'gui/text_image.c',
  'item_pool.c',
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
  'screen_effect.c',
  'scenes/bonus.c',
  'session.c',
  'scenes/ending.c',
  'scenes/game_over.c',
  'scenes/gameplay.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/pause.c',
  'scenes/scores.c',
  'scenes/select.c',
  'scenes/title.c',
  'settings.c',
  'sound.c',
  'stage.c',
  'game_time.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_angle_lib,
    stg_chain_lib,
    stg_engine_text_lib,
    stg_msg_lib,
    stg_note_lib,
    stg_pbg3_lib,
    stg_random_lib,
    stg_replay_files_lib,
    stg_scene_strategy_lib,
    stg_text_font_lib,
    stg_timer_lib,
    stg_wave_lib,
    core_scene_lib,
  ],
)

# Rewritten on every build; the compile reruns only when the version
# changed.
th06_version = custom_target(
  'th06_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th06', '@OUTPUT@'],
  build_always_stale: true,
)

th06_main_lib = static_library(
  'th06_main',
  'main.c',
  th06_strings[0],
  th06_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    stg_note_lib,
    stg_random_lib,
    stg_replay_files_lib,
  ],
)

# entry.c is the only source of the game that sees SDL's headers. It is a
# source of the executable, not of a library, because the entry point that
# Windows starts from (WinMain) is looked up only after the libraries are
# searched.
th06_sources = [files('entry.c')]
if host_machine.system() == 'windows'
  th06_sources += import('windows').compile_resources(
    'th06.rc',
    args: ['--include-dir', meson.current_build_dir(),
           '--include-dir', meson.project_source_root() / 'tools/packaging/th06'],
    depends: th06_version,
    depend_files: files('../../tools/packaging/th06/icon.ico'),
  )
endif

games += {
  'th06': {
    'sources': th06_sources,
    'title': '東方紅魔郷',
    'title_en': 'Touhou 06',
    'subtitle_en': 'the Embodiment of Scarlet Devil',
    'fonts': [
      'fonts/ipag.ttf',
      'fonts/ipagp.ttf',
    ],
    'strings': files('strings.txt'),
    'link_with': [th06_main_lib, th06_lib],
  },
}
