project('endorse', 'c', version: '0.1.2', license: 'GPL-2.0-only', meson_version: '>=0.61',
        default_options: ['c_std=gnu99', 'warning_level=2'])

endorse_deps = [dependency('elementary'), dependency('eet'),
                dependency('ecore-file'), dependency('ecore-evas'), dependency('efreet'), dependency('intl')]
i18n = import('i18n')
endorse_conf = configuration_data()
endorse_conf.set_quoted('ENDORSE_VERSION', meson.project_version())
endorse_conf.set_quoted('ENDORSE_LOCALE_DIR', get_option('prefix') / get_option('localedir'))
endorse_conf.set_quoted('ENDORSE_DATA_DIR', get_option('prefix') / get_option('datadir') / 'endorse')
endorse_conf.set_quoted('ENDORSE_ICON_FILE', get_option('prefix') / get_option('datadir') /
                       'icons/hicolor/scalable/apps/endorse.svg')
configure_file(output: 'endorse_build.h', configuration: endorse_conf)
endorse_inc = include_directories('.', 'src/lib')

subdir('po')
subdir('data/themes')
subdir('src/lib')
subdir('src/bin')

i18n.merge_file(input: 'data/endorse.desktop.in', output: 'endorse.desktop',
                type: 'desktop', po_dir: 'po', install: true,
                install_dir: get_option('datadir') / 'applications')
install_data('data/icons/endorse.svg',
             install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
install_data('data/icons/endorse-symbolic.svg',
             install_dir: get_option('datadir') / 'icons/hicolor/symbolic/apps')
