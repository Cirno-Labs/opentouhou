
if host_machine.system() == 'windows'
  test(
    'replay/retail/direct3d8',
    executable(
      'test_retail_direct3d8',
      'test_retail_direct3d8.c',
      'fakes/iat.c',
      '../../replay/retail/direct3d8.c',
      '../../replay/retail/fvf_dump.c',
      '../../replay/retail/pixels.c',
      '../../replay/retail/window.c',
      '../../replay/harness/draw_dump.c',
      implicit_include_directories: false,
      link_with: [test_lib],
      dependencies: [core_dep, sdl3, cc.find_library('user32')],
    ),
    suite: 'unit',
  )
  test(
    'replay/retail/direct3d9',
    executable(
      'test_retail_direct3d9',
      'test_retail_direct3d9.c',
      'fakes/iat.c',
      '../../replay/retail/direct3d9.c',
      '../../replay/retail/fvf_dump.c',
      '../../replay/retail/pixels.c',
      '../../replay/retail/window.c',
      '../../replay/harness/draw_dump.c',
      implicit_include_directories: false,
      link_with: [test_lib],
      dependencies: [core_dep, sdl3, cc.find_library('user32')],
    ),
    suite: 'unit',
    env: { 'TEST_DIR': tests_tmp / 'retail_direct3d9' },
  )
  test(
    'replay/retail/pixels',
    executable(
      'test_retail_pixels',
      'test_retail_pixels.c',
      '../../replay/retail/pixels.c',
      implicit_include_directories: false,
      link_with: [test_lib],
      dependencies: [core_dep],
    ),
    suite: 'unit',
  )
endif

test(
  'replay/harness/draw_dump',
  executable(
    'test_draw_dump',
    'test_draw_dump.c',
    '../../replay/harness/draw_dump.c',
    implicit_include_directories: false,
    link_with: [test_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3],
  ),
  suite: 'unit',
  env: { 'TEST_DIR': tests_tmp / 'draw_dump' },
)

test(
  'replay/bot',
  executable(
    'test_bot',
    'test_bot.c',
    '../../replay/bot/bot.c',
    implicit_include_directories: false,
    link_with: [core_ini_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3, cc_libm],
  ),
  suite: 'unit',
)

test(
  'replay/recorder',
  executable(
    'test_recorder',
    'test_recorder.c',
    implicit_include_directories: false,
    link_with: [test_lib, bot_lib],
    dependencies: [core_dep, sdl3, cc_libm],
  ),
  env: {'TEST_DIR': tests_tmp / 'recorder'},
  suite: 'unit',
)

# The game fake compiles once, for every part.
test_harness_game = static_library(
  'test_harness_game',
  '../harness_game.c',
  implicit_include_directories: false,
  dependencies: [sdl3],
  build_by_default: false,
).extract_all_objects(recursive: false)
foreach part : ['audio_events', 'script', 'case', 'state', 'compare', 'frame_ring', 'driver']
  test(
    'replay/harness/' + part,
    executable(
      'test_harness_' + part,
      'test_harness_' + part + '.c',
      objects: test_harness_game,
      implicit_include_directories: false,
      link_with: [test_lib, harness_lib],
      dependencies: [sdl3, zlib, avcodec, avutil, swscale, jpeg, cc_libm],
    ),
    env: { 'TEST_DIR': tests_tmp / 'harness_' + part },
    suite: 'unit',
  )
endforeach

test(
  'replay/harness/native',
  executable(
    'test_harness_native',
    'test_harness_native.c',
    implicit_include_directories: false,
    link_with: [test_lib, harness_native_lib, harness_lib, builtin_libs['th09']],
    dependencies: [core_dep, sdl3] + external_deps,
  ),
  env: { 'TEST_DIR': tests_tmp / 'harness_native' },
  suite: 'unit',
)

test(
  'replay/dosbox',
  executable(
    'test_dosbox',
    'test_dosbox.c',
    implicit_include_directories: false,
    link_with: [test_lib, harness_dosbox_lib, harness_lib],
    dependencies: [sdl3, zlib, avcodec, avutil, swscale, jpeg, cc_libm],
  ),
  env: { 'TEST_DIR': tests_tmp / 'dosbox' },
  suite: 'unit',
)

if host_machine.system() == 'linux'
  executable(
    'dosbox_cow_fixture', 'cow_fixture.c',
    implicit_include_directories: false,
    link_with: [hdi_builder_lib, core_io_lib, core_base_lib],
    dependencies: [sdl3, cc_libm],
  )
endif

test(
  'replay/th03/dosbox_port',
  executable(
    'test_th03_dosbox_port',
    'test_th03_dosbox_port.c',
    '../../replay/th03/dosbox_port.c',
    implicit_include_directories: false,
    link_with: [test_lib, th03_lib, th03_harness_lib, harness_lib],
    dependencies: [core_dep, test_deps, sdl3],
  ),
  suite: 'unit',
)

foreach game : ['06', '07', '08', '09']
  prefix = 'th' + game
  entry = static_library(
    prefix + '_recorder_replay_test_entry',
    '../../replay' / prefix / 'recorder.c',
    c_args: ['-Dmain=RecorderProgram_Main'],
    implicit_include_directories: false,
    dependencies: [core_dep, sdl3],
    build_by_default: false,
  )
  test(
    'replay/' + prefix + '/recorder_replay',
    executable(
      'test_' + prefix + '_recorder_replay',
      '..' / prefix / ('test_' + prefix + '_recorder_replay.c'),
      implicit_include_directories: false,
      link_with: [test_lib, entry, bot_lib, core_host_fonts_lib, get_variable(prefix + '_harness_lib'), get_variable(prefix + '_lib'), core_scene_lib, harness_lib, builtin_libs[prefix]],
      dependencies: [core_dep, test_deps, sdl3],
    ),
    suite: 'unit',
  )
endforeach

# The program's real entry gives its callbacks to the fake Recorder_Main.
# Tests exercise that public descriptor rather than including private source.
recorder_tests = {
  '02': {'sources': ['program', 'player', 'score', 'scene', 'fake'], 'objects': test_host_fake},
  '04': {'sources': ['program', 'player', 'score', 'gameplay', 'font_assets', 'boss'], 'extra': ['../th04/sound.c']},
  '05': {'sources': ['program', 'player', 'score', 'gameplay', 'boss']},
  '06': {'sources': ['player']},
  '07': {'sources': ['player']},
  '08': {'sources': ['player']},
  '09': {'sources': ['gui_state']},
}
foreach game, config : recorder_tests
  prefix = 'th' + game
  entry = static_library(
    prefix + '_recorder_test_entry',
    '../../replay' / prefix / 'recorder.c',
    c_args: ['-Dmain=RecorderProgram_Main'],
    implicit_include_directories: false,
    dependencies: [core_dep, sdl3],
    build_by_default: false,
  )
  sources = ['..' / prefix / ('test_' + prefix + '_recorder.c')] + config.get('extra', [])
  foreach name : config.get('sources')
    sources += ['..' / prefix / 'fakes' / (name + '.c')]
  endforeach
  test(
    'replay/' + prefix + '/recorder',
    executable(
      'test_' + prefix + '_recorder',
      sources,
      objects: config.get('objects', []),
      implicit_include_directories: false,
      link_with: [test_lib, entry, bot_lib, core_host_fonts_lib, get_variable(prefix + '_harness_lib'), get_variable(prefix + '_lib'), core_scene_lib, harness_lib, builtin_libs[prefix]],
      dependencies: [core_dep, test_deps, sdl3],
    ),
    suite: 'unit',
  )
endforeach
