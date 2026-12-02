th03_lib = static_library(
  'th03_lib',
  'screens/music_room.c', 'screens/ending.c', 'screens/cutscene.c',
  'screens/game_over.c', 'screens/scores.c', 'screens/winner.c',
  'gameplay.c', 'screens/results.c', 'screens/pause.c', 'bosses/boss.c', 'bosses/reimu.c', 'bosses/mima.c', 'bosses/marisa.c', 'bosses/ellen.c', 'bosses/kotohime.c', 'bosses/kana.c', 'bosses/rikako.c', 'bosses/chiyuri.c', 'bosses/yumemi.c', 'bomb.c', 'extra.c', 'audio.c', 'charge.c', 'gauge.c', 'combat.c', 'bullets.c', 'score.c', 'player_cpu.c', 'player_human.c', 'target.c', 'player.c', 'shots.c', 'effects.c', 'collision.c', 'enemies.c', 'background.c', 'hud.c', 'screens/stage_intro.c', 'screens/selection.c', 'assets/pictures.c', 'screens/main_menu.c', 'screens/title.c', 'screens/opening.c', 'hooks.c', 'input.c', 'random.c', 'session.c', 'settings.c', 'wait.c', 'assets/fonts.c', 'display/patterns.c', 'display/video.c', 'display/palette.c', 'display/text.c', 'display/draw.c', 'display/present.c', 'assets/data.c', 'assets/sprites.c', 'assets/scripts.c', 'assets/saves.c',
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
)

th03_version = custom_target(
  'th03_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th03', '@OUTPUT@'],
  build_always_stale: true,
)

th03_main_lib = static_library(
  'th03_main', 'program.c', th03_version,
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
)

th03_sources = [files('entry.c')]
if host_machine.system() == 'windows'
  th03_sources += import('windows').compile_resources(
    'th03.rc',
    args: ['--include-dir', meson.current_build_dir(),
           '--include-dir', meson.project_source_root() / 'tools/packaging/th03'],
    depends: th03_version,
    depend_files: files('../../tools/packaging/th03/icon.ico'),
  )
endif

games += {
  'th03': {
    'sources': th03_sources,
    'title': '東方夢時空',
    'title_en': 'Touhou 03',
    'subtitle_en': 'Phantasmagoria of Dim.Dream',
    'hdi': true,
    'fonts': ['fonts/shnmk16.bdf', 'fonts/shnm8x16r.bdf'],
    'link_with': [th03_main_lib, th03_lib],
  },
}
