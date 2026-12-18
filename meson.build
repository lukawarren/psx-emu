project(
  'psx-emu',
  'cpp',
  version : '0.1.0',
  default_options : [
    'cpp_std=c++20',
    'buildtype=debugoptimized',
    'warning_level=3',
    'b_lto=true'
  ]
)

cc = meson.get_compiler('cpp')

# Args
cpp_args = []

if cc.get_id() == 'msvc'
  cpp_args += [
    '/W4',
    '/GL'
  ]
else
  cpp_args += [
    '-Wpedantic',
    '-Wconversion',
    '-Wsign-conversion',
    '-Wundef',
    '-Wdouble-promotion',
    '-Wformat=2',
    '-O3',
    '-ffast-math',
    '-funroll-loops',
    '-fomit-frame-pointer' # Free up a register
  ]

  # GCC-specific optimisations
  if cc.get_id() == 'gcc'
    cpp_args += [
      '-ftree-vectorize', # Auto-vectorization
      '-fno-semantic-interposition' # Better inlining
    ]
  endif

  # Clang-specific optimisations
  if cc.get_id() == 'clang'
    cpp_args += [
      '-Wno-implicit-int-conversion', # Clang is overzealous
      '-fvectorize',
      '-fslp-vectorize'
    ]
  endif
endif

add_project_arguments(cpp_args, language : 'cpp')

# Link-time optimization flags
link_args = []
if cc.get_id() != 'msvc'
  link_args += ['-flto']
endif

# Dependencies
sdl3_dep = dependency('sdl3', required: true)
libcue_dep = dependency('libcue', required: true)
fmt_dep = dependency('fmt', required: true)

# Headers
avocado_cdrom_inc = include_directories(
  'external/avocado_cdrom/include',
  'external/avocado_cdrom/include/disc',
  'external/avocado_cdrom/include/sound',
  'external/avocado_cdrom/include/utils'
)
inc = include_directories('include', 'external/dbg-macro')
avocado_cdrom_public_inc = include_directories('external/avocado_cdrom/include', is_system: true)
pch = 'include/common.h'

# Temporary Avocado CD-ROM implementation (warnings disabled)
avocado_cdrom_lib = static_library(
  'avocado_cdrom',
  files(
    'external/avocado_cdrom/src/cdrom.cpp',
    'external/avocado_cdrom/src/commands.cpp',
    'external/avocado_cdrom/src/position.cpp',
    'external/avocado_cdrom/src/subchannel_q.cpp',
    'external/avocado_cdrom/src/disc.cpp',
    'external/avocado_cdrom/src/bcd.cpp',
    'external/avocado_cdrom/src/adpcm.cpp',
    'external/avocado_cdrom/src/tables.cpp',
    'external/avocado_cdrom/src/avocado_disc.cpp'
  ),
  include_directories: avocado_cdrom_inc,
  dependencies: [fmt_dep],
  cpp_args: ['-w']
)

# Sources
src_files = files(
  'src/main.cpp',
  'src/cpu.cpp',
  'src/bus.cpp',
  'src/gpu.cpp',
  'src/gte.cpp',
  'src/drive.cpp',
  'src/controller.cpp',
  'src/spu.cpp',
  'src/cue.cpp',
  'src/io.cpp',
  'src/trace.cpp',
  'src/renderer.cpp'
)

# Executable
executable(
  'psx-emu',
  src_files,
  include_directories: [inc, avocado_cdrom_public_inc],
  cpp_pch: pch,
  install: false,
  dependencies: [sdl3_dep, libcue_dep, fmt_dep],
  link_with: avocado_cdrom_lib,
  link_args: link_args
)