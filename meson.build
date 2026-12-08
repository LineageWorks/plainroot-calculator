project(
  'plainroot-calculator',
  'cpp',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'cpp_std=c++23',
    'default_library=shared',
  ],
)

toolkit_dep = dependency('plainroot-toolkit', version: '>= 0.15.0')
ui_dep = dependency('plainroot-ui', version: '>= 0.39.0')
core_dep = dependency('plainroot-core', version: '>= 0.1.0')
i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
qalculate_dep = dependency('libqalculate', version: '>= 4.0.0')
graph_dep = dependency('plainroot-graph', version: '>= 0.1.0')
render_dep = dependency('plainroot-render', version: '>= 0.8.0')

subdir('po')

executable(
  'plainroot-calculator',
  [
    'src/main.cpp',
    'src/calculator_engine.cpp',
    'src/calculator_graph_view.cpp',
    'src/calculator_ui.cpp',
    'src/calculator_history_view.cpp',
    'src/calculator_ui_layout.cpp',
  ],
  include_directories: include_directories('src'),
  dependencies: [toolkit_dep, ui_dep, core_dep, i18n_dep, qalculate_dep,
                 graph_dep, render_dep],
  install: true,
)

calculator_graph_tests = executable(
  'plainroot-calculator-graph-tests',
  ['tests/graph_engine_test.cpp', 'src/calculator_engine.cpp'],
  include_directories: include_directories('src'),
  dependencies: [i18n_dep, qalculate_dep],
  build_by_default: get_option('build_tests'),
)
test('calculator bounded function sampling and deadlines', calculator_graph_tests,
     timeout: 15)

calculator_graph_view_tests = executable(
  'plainroot-calculator-graph-view-tests',
  ['tests/graph_view_adaptive_test.cpp', 'src/calculator_engine.cpp',
   'src/calculator_graph_view.cpp', 'src/calculator_ui.cpp',
   'src/calculator_history_view.cpp', 'src/calculator_ui_layout.cpp'],
  include_directories: include_directories('src'),
  dependencies: [toolkit_dep, ui_dep, core_dep, i18n_dep, qalculate_dep,
                 graph_dep, render_dep],
  build_by_default: get_option('build_tests'),
)
test('calculator graph view responsive layout, RTL, multi-function plotting, keyboard, and pointer inspection',
     calculator_graph_view_tests, timeout: 15)
test('calculator graph controls reflow with enlarged German text',
     calculator_graph_view_tests,
     args: ['--german-layout', meson.current_build_dir() / 'po'],
     env: ['LC_ALL=de_DE.UTF-8', 'LANGUAGE=de'],
     depends: calculator_catalogs[0],
     timeout: 15)

install_data(
  'data/org.plainroot.Calculator.desktop',
  install_dir: get_option('datadir') / 'applications',
)
install_data(
  'data/icons/hicolor/scalable/apps/org.plainroot.Calculator.svg',
  install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps',
)
