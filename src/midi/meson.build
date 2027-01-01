# System MIDI out has one backend per platform.
if host_machine.system() == 'emscripten'
  midi_system_source = 'system/web.c'
  midi_system = dependency('', required: false)
elif host_machine.system() == 'windows'
  midi_system_source = 'system/winmm.c'
  midi_system = meson.get_compiler('c').find_library('winmm')
elif host_machine.system() == 'darwin'
  midi_system_source = 'system/coremidi.c'
  midi_system = dependency(
    'appleframeworks', modules: ['CoreFoundation', 'CoreMIDI'],
  )
else
  midi_system_source = 'system/alsa.c'
  midi_system = dependency('dl')
endif

# MIDI songs and the synths that play them, one library for the
# layer.
midi_lib = static_library(
  'midi',
  'mmd.c',
  'player.c',
  'session.c',
  'smf.c',
  'song.c',
  'synth.c',
  'system.c',
  'sf2/bank.c',
  'sf2/effects.c',
  'sf2/synth.c',
  'sf2/voice.c',
  'sc88/board.c',
  'sc88/h8500.c',
  'sc88/lsp.c',
  'sc88/sub.c',
  'sc88/xp.c',
  midi_system_source,
  implicit_include_directories: false,
  dependencies: [midi_system, cc_libm],
)

midi_dep = declare_dependency(link_with: [midi_lib])
