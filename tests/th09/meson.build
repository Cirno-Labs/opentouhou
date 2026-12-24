# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources that it lists. The variables in env
# point TEST_DIR and XDG_DATA_HOME to its directory under tmp, named
# after part, and TEST_FONT_DIR to the built-in fonts.
test_fonts = meson.project_source_root() / 'data' / 'fonts'
th09_data = [
  'th09_data.c',
  '../pbgz_builder.c',
]
th09_anm = th09_data + [
  'th09_anm_builder.c',
  '../gfx_recorder.c',
]
th09_menu = th09_anm + ['th09_menu_setup.c']
th09_ecl = th09_anm + [
  'th09_ecl_builder.c',
  'th09_ecl_setup.c',
]
th09_test_libs = [
  th09_lib, stg_angle_lib, core_scene_lib, stg_scene_strategy_lib, stg_chain_lib, stg_note_lib, stg_random_lib, stg_replay_files_lib, stg_sse_lib, stg_timer_lib, stg_pbgz_lib, stg_pbg4_lib,
  stg_crypt_lib, stg_lzss_lib,
  test_engine_file_lib, core_json_lib, core_vfs_lib, core_archive_lib, core_audio_lib, core_config_lib, core_ini_lib, core_io_lib,
  core_math_lib, core_base_lib, core_gfx_lib, core_image_lib, test_fonts_lib,
]
th09_tests = {
    'th09/anm': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/anm/draw': {'sources': ['../gfx_recorder.c']},
    'th09/anm/text': {
      'sources': ['../gfx_recorder.c'],
      'env': ['TEST_FONT_DIR'],
    },
    'th09/anm/vm': {},
    'th09/ascii': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/bullet_pool': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/buttons': {'deps': [test_deps]},
    'th09/data': {
      'sources': th09_anm,
      'deps': [sdl3],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/effect_pool': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/engine_config': {},
    'th09/game': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/network': {
      'sources': ['../net_backend_fake.c'],
      'deps': [sdl3, core_net_dep],
    },
    'th09/playfield': {'deps': [test_deps]},
    'th09/progress': {},
    'th09/replay': {},
    # Reads the demos of th09.dat and the replays of $TH09_DATA, and skips
    # without it.
    'th09/replay/retail': {},
    'th09/saves': {'env': ['TEST_DIR']},
    # Reads $TH09_DATA/score.dat, and skips without it.
    'th09/saves/retail': {},
    'th09/screen_effect': {'sources': ['../gfx_recorder.c']},
    'th09/session': {},
    'th09/player': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/player_characters': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/player_cpu': {
      'sources': th09_ecl,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/player_shot_type': {'sources': th09_data, 'env': ['TEST_DIR']},
    'th09/spell_card': {
      'sources': th09_ecl,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/stage': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/msg_patches': {
      'libs': [mods_lib],
    },
    'th09/score_entry': {
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/gui': {
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/enemy': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Builds its script files and runs them on enemies of SIDE_P1.
    'th09/enemy_ecl': {
      'sources': th09_ecl,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Runs each function of opcodes 136 and 137.
    'th09/enemy_ecl_patterns': {
      'sources': th09_ecl,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/enemy/timeline': {
      'sources': th09_anm,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/ex_attack': {
      'sources': th09_ecl,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    # Also reads the retail endings in $TH09_DATA, with that test skipped
    # without it.
    'th09/scenes/ending': {
      'part': 'th09_ending',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/gameplay': {
      'part': 'th09_gameplay',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/music_room': {
      'part': 'th09_music_room',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/options': {
      'part': 'th09_options',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/replays': {
      'part': 'th09_replays',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/scores': {
      'part': 'th09_scores',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/select': {
      'part': 'th09_select',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/scenes/title': {
      'part': 'th09_title',
      'sources': th09_menu,
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
    'th09/sound': {
      'sources': th09_data + ['../audio_backend_fake.c'],
      'deps': [sdl3, avcodec, avutil, avformat, swresample, cc_libm],
      'env': ['TEST_DIR', 'XDG_DATA_HOME'],
    },
}

# Each test's sources beyond its own compile once, into
# th09_test_objects, and the test takes their objects from there. They
# link as objects, ahead of the libraries, as the fakes need.
th09_test_sources = []
foreach name, t : th09_tests
  foreach source : t.get('sources', [])
    if source not in th09_test_sources
      th09_test_sources += source
    endif
  endforeach
endforeach
th09_test_objects = static_library(
  'th09_test_objects',
  th09_test_sources,
  th09_strings[0],
  implicit_include_directories: false,
  dependencies: [core_dep, sdl3],
  build_by_default: false,
)
# Every test loads the game's strings.txt before its cases run.
th09_test_strings = static_library(
  'th09_test_strings',
  '../test_strings.c',
  test_strings_files['th09'],
  th09_strings[0],
  c_args: ['-DTEST_STRINGS_HEADER="th09/strings.h"'],
  implicit_include_directories: false,
  dependencies: [core_dep],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach name, t : th09_tests
  part = t.get('part', name.replace('/', '_'))
  t_objects = [th09_test_objects.extract_objects(t.get('sources', []))]
  t_objects += th09_test_strings
  # A test links the host fake unless it says 'host': false.
  if t.get('host', true)
    t_objects += test_host_fake
  endif
  env = {}
  foreach var : t.get('env', [])
    env += {var: var == 'TEST_FONT_DIR' ? test_fonts : tests_tmp / part}
  endforeach
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      th09_strings[0],
      objects: t_objects,
      implicit_include_directories: false,
      link_with: th09_test_libs + t.get('libs', []),
      dependencies: t.get('deps', [sdl3]),
    ),
    env: env,
    suite: 'unit',
  )
endforeach
