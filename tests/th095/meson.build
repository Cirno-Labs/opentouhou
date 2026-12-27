# Each runs test_<part>.c, part being its name with underscores for
# slashes, with the extra sources that it lists.
th095_test_libs = [
  th095_lib, stg_chain_lib, core_json_lib, core_vfs_lib, core_archive_lib, core_config_lib,
  core_ini_lib, core_io_lib, core_math_lib, core_base_lib, core_gfx_lib, core_image_lib,
]
th095_tests = {
    'th095/buttons': {'deps': [test_deps]},
    'th095/game': {'deps': [test_deps]},
    'th095/settings': {},
}

foreach name, t : th095_tests
  part = t.get('part', name.replace('/', '_'))
  test(
    name,
    executable(
      'test_' + part,
      'test_' + part + '.c',
      t.get('sources', []),
      objects: [test_host_fake],
      implicit_include_directories: false,
      link_with: th095_test_libs,
      dependencies: t.get('deps', [sdl3]),
    ),
    suite: 'unit',
  )
endforeach
