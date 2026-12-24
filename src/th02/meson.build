# The game's text: strings.h names each string, and strings.c reads them
# from opentouhou/strings.txt, which the game carries as a built-in file.
th02_strings = custom_target(
  'th02_strings',
  input: 'strings.txt',
  output: [
    'strings.h',
    'strings.c',
  ],
  command: [python3, strings_code, 'th02', '@INPUT@', '@OUTPUT0@', '@OUTPUT1@'],
)

th02_lib = static_library(
  'th02_lib',
  th02_strings,
  'assets/loaders/data.c',
  'assets/loaders/sprite_assets.c',
  'assets/loaders/gameplay.c',
  'assets/loaders/pictures.c',
  'audio.c',
  'boss.c',
  'boss/marisa.c',
  'boss/meira.c',
  'boss/mima.c',
  'boss/rika.c',
  'boss/sigma.c',
  'boss/stones.c',
  'dialogue.c',
  'wait.c',
  'assets/loaders/stage_assets.c',
  'stage.c',
  'gameplay.c',
  'heap.c',
  'effect_pool.c',
  'bullet_pool.c',
  'pillar_pool.c',
  'enemy_pool.c',
  'item_pool.c',
  'player.c',
  'shot_pool.c',
  'bomb.c',
  'background.c',
  'playfield.c',
  'hud.c',
  'input.c',
  'assets/loaders/tiles.c',
  'display/draw.c',
  'display/patterns.c',
  'assets/loaders/scripts.c',
  'display/text.c',
  'performance.c',
  'score.c',
  'assets/loaders/saves.c',
  'session.c',
  'settings.c',
  'assets/loaders/font_assets.c',
  'assets/loaders/ending.c',
  'assets/loaders/music_room.c',
  'assets/loaders/options.c',
  'assets/loaders/high_scores.c',
  'assets/loaders/select.c',
  'assets/loaders/title.c',
  'display/video.c',
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [
    pc98_pmd_lib,
    pc98_present_lib,
    pc98_scene_strategy_lib,
    pc98_vsync_lib,
    pc98_zun_bfnt_lib,
    pc98_zun_logo1_lib,
    pc98_zun_math16_lib,
    pc98_zun_menu_lib,
    pc98_zun_palette_lib,
    pc98_zun_pf_lib,
    pc98_zun_pi_lib,
    pc98_zun_random_lib,
    pc98_zun_sprite_sheet_lib,
  ],
)

th02_version = custom_target(
  'th02_version',
  output: 'version.h',
  command: [python3, files('../../tools/meson/version_header'), 'th02', '@OUTPUT@'],
  build_always_stale: true,
)

th02_main_lib = static_library(
  'th02_main',
  th02_strings[0],
  'high_scores.c',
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
  'scenes/high_scores.c',
  'scenes/name_entry.c',
  'scenes/select.c',
  'scenes/title.c',
  th02_version,
  implicit_include_directories: false,
  dependencies: [core_dep],
  link_with: [pc98_scene_strategy_lib, core_scene_lib],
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
    'strings': files('strings.txt'),
    'link_with': [th02_main_lib, th02_lib],
  },
}
