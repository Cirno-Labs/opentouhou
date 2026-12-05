th02_lib = static_library(
  'th02_lib',
  'assets/loaders/data.c',
  'assets/loaders/sprites.c',
  'assets/loaders/pictures.c',
  'audio.c',
  'bosses/boss.c',
  'bosses/fights/marisa.c',
  'bosses/fights/meira.c',
  'bosses/fights/mima.c',
  'bosses/fights/rika.c',
  'bosses/fights/sigma.c',
  'bosses/fights/stones.c',
  'dialogue.c',
  'wait.c',
  'assets/loaders/stages.c',
  'stage.c',
  'gameplay.c',
  'heap.c',
  'effects.c',
  'bullets.c',
  'pillars.c',
  'enemies.c',
  'items.c',
  'player.c',
  'shots.c',
  'bomb.c',
  'background.c',
  'playfield.c',
  'hud.c',
  'input.c',
  'menu.c',
  'assets/loaders/tiles.c',
  'display/palette.c',
  'display/draw.c',
  'display/patterns.c',
  'assets/loaders/scripts.c',
  'display/present.c',
  'display/text.c',
  'random.c',
  'performance.c',
  'score.c',
  'assets/loaders/saves.c',
  'session.c',
  'settings.c',
  'assets/loaders/fonts.c',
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
  'scene.c',
  'scenes/bonus.c',
  'scenes/ending.c',
  'scenes/game_over.c',
  'scenes/gameplay.c',
  'scenes/logo.c',
  'scenes/music_room.c',
  'scenes/options.c',
  'scenes/pause.c',
  'scenes/scores.c',
  'scenes/select.c',
  'scenes/title.c',
  th02_version,
  implicit_include_directories: false,
  dependencies: [core_dep, pc98_dep],
  link_with: [pc98_scene_strategy_lib, shell_scene_lib],
)

th02_sprites = [
  'bombpart.bmp',
  'pellet.bmp',
  'pointnum.bmp',
  'sparks.bmp',
  'verdict.bmp',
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
    'hdi': true,
    'fonts': [
      'fonts/shnmk16.bdf',
      'fonts/shnm8x16r.bdf',
    ],
    'builtin_dir': meson.current_source_dir() / 'sprites',
    'builtins': th02_sprites,
    'link_with': [th02_main_lib, th02_lib],
  },
}
