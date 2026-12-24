# The tests of the Python tools under tools/ run with the Python of the
# build. They need neither a built program nor the network.
foreach name : [
  'api_shape', 'changelog', 'commit_msg', 'compare_retail', 'compare_retail_remote', 'definition_spacing', 'harness', 'harness_recapture', 'header_spacing', 'include_paths',
  'layers', 'meson_lists', 'module_exports', 'module_intro', 'othpatch_release',
  'package_docs', 'package_files', 'release_index', 'run_cases', 'shared_modules', 'slow_tests',
  'stamps', 'ternary_wrap', 'trailing_comma', 'umbrella_includes', 'versioning', 'void_cast',
]
  test(
    'tools/' + name,
    python,
    args: [run_cases, files('test_' + name + '.py')],
    suite: ['unit', 'tools'],
  )
endforeach
