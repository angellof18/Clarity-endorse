endorse_edje_cc = find_program('edje_cc')
endorse_theme_artwork = files(
  'artwork/endorse_post_it_body.svg',
  'artwork/endorse_post_it_header.svg',
  'artwork/endorse_post_it_footer.svg',
  'artwork/endorse_post_it_motion.svg',
  'artwork/endorse_parchment_body.svg',
  'artwork/endorse_blue_hour_body.svg',
  'artwork/endorse_voltage_body.svg',
  'artwork/endorse_midnight_body.svg',
  'artwork/endorse_window_shadow.png',
  'artwork/endorse_button_paper.svg',
  'artwork/endorse_menu.svg',
  'artwork/endorse_shuffle.svg',
  'artwork/endorse_favourite.svg',
  'artwork/endorse_favourite_empty.svg',
  'artwork/endorse_blue_hour_motion.svg',
  'artwork/endorse_midnight_motion.svg',
  'artwork/endorse_parchment_motion.svg',
  'artwork/endorse_voltage_motion.svg',
  'artwork/endorse_panel.svg',
  'artwork/endorse_panel_line.svg',
  'artwork/endorse_check_off.svg',
  'artwork/endorse_check_on.svg',
  'artwork/endorse_check_tick.svg',
)
endorse_theme = custom_target('endorse-theme', input: 'endorse_theme.edc',
  output: 'endorse.edj',
  command: [endorse_edje_cc, '-id', meson.current_source_dir() / 'artwork', '@INPUT@', '@OUTPUT@'],
  depend_files: endorse_theme_artwork, build_by_default: true, install: true,
  install_dir: get_option('datadir') / 'endorse/themes')

install_data('AUTHORS.artwork', 'COPYING.equation', 'COPYING.scribble',
  install_dir: get_option('datadir') / 'endorse/themes')
