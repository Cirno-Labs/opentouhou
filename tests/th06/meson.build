# Each runs test_<part>.c, part being its name with underscores for
# slashes unless it gives its own, with the extra sources and libs that it
# lists.
# The variables in env point TEST_DIR and XDG_DATA_HOME to its directory
# under tmp, named after dir or part, and TEST_FONT_DIR to the built-in
# fonts.
th06_data = [
  '../gfx_recorder.c',
  'anm_builder.c',
  '../pbg3_builder.c',
  'th06_data.c',
]
th06_test_libs = [
  test_json_lib, th06_lib, stg_note_lib, stg_msg_lib, msg_check_lib, stg_pbg3_lib,
  test_engine_file_lib, core_json_lib, core_vfs_lib, core_audio_lib, core_config_lib, core_ini_lib,
  core_io_lib, core_math_lib, core_base_lib, core_gfx_lib, core_image_lib, test_fonts_lib,
]
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th06_tests = {
    'th06/ascii': {
      'sources': [
        '../gfx_recorder.c',
        'fakes/anm.c',
        'fakes/gameplay.c',
      ],
      'deps': [test_deps],
    },
    'th06/scenes/pause': {
      'part': 'th06_pause',
      'sources': ['../gfx_recorder.c'],
      'deps': [test_deps],
    },
    'th06/scenes/bonus': {
      'part': 'th06_bonus',
      'deps': [test_deps],
    },
    'th06/scenes/game_over': {
      'part': 'th06_game_over',
      'sources': ['../gfx_recorder.c'],
      'deps': [test_deps],
    },
    'th06/replay': {'deps': [test_deps]},
    'th06/replay_format': {'deps': [test_deps]},
    'th06/gameplay': {'deps': [test_deps]},
    'th06/progress': {},
    'th06/saves': {'env': ['TEST_DIR']},
    'th06/engine_config': {},
    'th06/settings': {},
    'th06/scenes/scores': {
      'part': 'th06_scores',
      'sources': th06_data + [
        'fakes/gui.c',
      ],
      # Mounts a patch as the host mounts mods.
      'libs': [mods_lib],
      'env': ['TEST_DIR', 'TEST_FONT_DIR'],
    },
    'th06/scenes/title': {
      'part': 'th06_title',
      'sources': th06_data + ['fakes/gameplay.c'],
      'env': ['TEST_DIR'],
    },
    'th06/scenes/ending': {
      'part': 'th06_ending',
      'sources': th06_data,
      'env': ['TEST_DIR'],
    },
    'th06/scenes/music_room': {
      'part': 'th06_music_room',
      'sources': th06_data,
      'env': ['TEST_DIR', 'TEST_FONT_DIR'],
    },
    'th06/anm': {'sources': th06_data, 'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR']},
    'th06/buttons': {'deps': [test_deps]},
    'th06/session': {'deps': [test_deps]},
    'th06/playfield': {'sources': ['../gfx_recorder.c'], 'deps': [test_deps]},
    'th06/bomb': {
      'sources': th06_data + [
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/screen_effect.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/bullet_pool': {
      'sources': th06_data + [
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/item_pool': {
      'sources': th06_data + [
        'fakes/bullet_pool.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/player': {
      'sources': th06_data + [
        'fakes/bomb.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/scene': {'sources': th06_data + ['fakes/gameplay.c'], 'env': ['TEST_DIR']},
    'th06/screen_effect': {'sources': ['../gfx_recorder.c'], 'deps': [test_deps]},
    'th06/sound': {
      'sources': [
        '../audio_backend_fake.c',
        '../pbg3_builder.c',
        'th06_data.c',
      ],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR'],
    },
    'th06/stage': {'sources': th06_data, 'env': ['TEST_DIR', 'XDG_DATA_HOME']},
    'th06/enemy_ecl': {
      'sources': [
        'anm_builder.c',
        'ecl_builder.c',
        '../pbg3_builder.c',
        'th06_data.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/enemy.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/player.c',
        'fakes/stage.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/enemy': {
      'sources': th06_data + [
        'ecl_builder.c',
        'fakes/bullet_pool.c',
        'fakes/effect_pool.c',
        'fakes/gui.c',
        'fakes/gui_draw.c',
        'fakes/item_pool.c',
        'fakes/player.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th06/effect_pool': {'sources': th06_data, 'env': ['TEST_DIR', 'XDG_DATA_HOME']},
    'th06/gui': {
      'sources': th06_data + ['fakes/stage.c'],
      'env': ['TEST_DIR', 'XDG_DATA_HOME', 'TEST_FONT_DIR'],
    },
    # Also rereads the retail dialogue in $TH06_DATA, with that test
    # skipped without it.
    'th06/data': {
      'sources': [
        '../pbg3_builder.c',
        'th06_data.c',
      ],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
}
# Each test's sources beyond its own compile once, into
# th06_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th06_test_sources = []
foreach name, t : th06_tests
  foreach source : t.get('sources', [])
    if source not in th06_test_sources
      th06_test_sources += source
    endif
  endforeach
endforeach
th06_test_objects = static_library(
  'th06_test_objects',
  th06_test_sources,
  th06_strings[0],
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)
# Every test loads the game's strings.txt before its cases run.
th06_test_strings = static_library(
  'th06_test_strings',
  '../test_strings.c',
  test_strings_files['th06'],
  th06_strings[0],
  c_args: ['-DTEST_STRINGS_HEADER="th06/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th06_tests
  part = t.get('part', name.replace('/', '_'))
  t_objects = [th06_test_objects.extract_objects(t.get('sources', []))]
  t_objects += th06_test_strings
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  env = {}
  foreach var : t.get('env', [])
    env += {var: var == 'TEST_FONT_DIR' ? test_fonts : tests_tmp / t.get('dir', part)}
  endforeach
  test(
    name,
    executable(
      'test_' + part,
      t.get('main', 'test_' + part + '.c'),
      th06_strings[0],
      objects: t_objects,
      c_args: t.get('c_args', []),
      implicit_include_directories: false,
      link_with: th06_test_libs + t.get('libs', []),
      dependencies: t.get('deps', [sdl3]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach

