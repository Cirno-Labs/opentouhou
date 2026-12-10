# Each entry describes one th05 test executable beyond its own
# 'test_th05_<name>.c': extra sources, its suite env and whether it links
# th05_main_lib ('main: true': the program and the scene driver).
th05_tests = [
  {'name': 'program', 'sources': test_host_fake, 'main': true},
  {'name': 'input'},
  {'name': 'session'},
  {'name': 'settings', 'env': {'TEST_DIR': tests_tmp / 'th05' / 'settings'}},
]

foreach t : th05_tests
  t_name = t.get('name')
  t_sources = ['test_th05_' + t_name + '.c'] + t.get('sources', [])
  t_libs = [test_lib]
  if t.get('main', false)
    t_libs += [th05_main_lib]
  endif
  t_libs += [th05_lib, core_scene_lib]
  test(
    'th05/' + t_name,
    executable(
      'test_th05_' + t_name,
      t_sources,
      implicit_include_directories: false,
      link_with: t_libs,
      dependencies: [core_dep, test_deps],
    ),
    suite: 'unit',
    env: t.get('env', {}),
  )
endforeach
