th03_lib = static_library(
  'th03_lib',
  'assets/music_room.c', 'screens/music_room.c',
  'assets/ending.c', 'screens/ending.c',
  'assets/cutscene.c', 'screens/cutscene.c',
  'assets/game_over.c', 'screens/game_over.c',
  'assets/scores.c', 'screens/scores.c', 'assets/winner.c', 'screens/winner.c',
  'gameplay.c', 'screens/results.c', 'assets/battle.c', 'screens/pause.c', 'bosses/boss.c', 'bosses/reimu.c', 'bosses/mima.c', 'bosses/marisa.c', 'bosses/ellen.c', 'bosses/kotohime.c', 'bosses/kana.c', 'bosses/rikako.c', 'bosses/chiyuri.c', 'bosses/yumemi.c', 'bomb.c', 'extra.c', 'audio.c', 'charge.c', 'gauge.c', 'combat.c', 'bullets.c', 'score.c', 'cpu.c', 'target.c', 'player.c', 'shots.c', 'effects.c', 'collision.c', 'enemies.c', 'background.c', 'hud.c', 'screens/stage_intro.c', 'screens/selection.c', 'assets/selection.c', 'assets/stage_intro.c', 'assets/pictures.c', 'screens/main_menu.c', 'screens/title.c', 'screens/opening.c', 'hooks.c', 'input.c', 'random.c', 'session.c', 'settings.c', 'wait.c', 'assets/fonts.c', 'assets/opening.c', 'display/patterns.c', 'display/video.c', 'display/palette.c', 'display/text.c', 'display/draw.c', 'display/present.c', 'assets/data.c', 'assets/sprites.c', 'assets/scripts.c', 'assets/saves.c',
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

games += {
  'th03': {
    'sources': files('entry.c'),
    'fonts': ['fonts/shnmk16.bdf', 'fonts/shnm8x16r.bdf'],
    'link_with': [th03_main_lib, th03_lib],
  },
}
