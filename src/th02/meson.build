th02_lib = static_library(
  'th02_lib',
  'assets/archive.c',
  'assets/sprites.c',
  'assets/pictures.c',
  'audio.c',
  'bosses/boss.c',
  'bosses/marisa.c',
  'bosses/meira.c',
  'bosses/mima.c',
  'bosses/rika.c',
  'bosses/sigma.c',
  'bosses/stones.c',
  'dialogue.c',
  'ending/assets.c',
  'screens/ending.c',
  'wait.c',
  'assets/demos.c',
  'screens/game_over.c',
  'assets/stages.c',
  'stage.c',
  'screens/bonus.c',
  'gameplay/gameplay.c',
  'effects.c',
  'bullets.c',
  'pillars.c',
  'enemies.c',
  'items.c',
  'player.c',
  'shots.c',
  'bomb.c',
  'background.c',
  'hud.c',
  'input.c',
  'screens/menu.c',
  'assets/tiles.c',
  'assets/music.c',
  'opening/assets.c',
  'screens/opening.c',
  'screens/options.c',
  'screens/main_menu.c',
  'screens/music_room.c',
  'screens/pause.c',
  'screens/scores.c',
  'screens/shot_select.c',
  'display/palette.c',
  'display/draw.c',
  'display/patterns.c',
  'assets/scripts.c',
  'display/present.c',
  'display/text.c',
  'random.c',
  'performance.c',
  'score.c',
  'assets/saves.c',
  'session.c',
  'settings.c',
  'assets/fonts.c',
  'screens/title.c',
  'assets/fields.c',
  'display/video.c',
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
)

th02_version = custom_target(
  'th02_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th02', '@OUTPUT@'],
  build_always_stale: true,
)

th02_main_lib = static_library(
  'th02_main',
  'program.c',
  th02_version,
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
)

th02_sprites = [
  'bombpart.bmp', 'pellet.bmp', 'pointnum.bmp', 'sparks.bmp', 'verdict.bmp',
]

th02_sources = [files('entry.c')]
if host_machine.system() == 'windows'
  th02_sources += import('windows').compile_resources(
    'th02.rc',
    args: ['--include-dir', meson.current_build_dir(),
           '--include-dir', meson.project_source_root() / 'tools/packaging/th02'],
    depends: th02_version,
    depend_files: files('../../tools/packaging/th02/icon.ico'),
  )
endif

games += {
  'th02': {
    'sources': th02_sources,
    'title': '東方封魔録',
    'title_en': 'Touhou 02',
    'subtitle_en': 'the Story of Eastern Wonderland',
    'fonts': ['fonts/shnmk16.bdf', 'fonts/shnm8x16r.bdf'],
    'builtin_dir': meson.current_source_dir() / 'sprites',
    'builtins': th02_sprites,
    'link_with': [th02_main_lib, th02_lib],
  },
}
