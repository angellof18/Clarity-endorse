# Endorse

Endorse is an Elementary notes application.

![Post-it theme showing a picnic note, Favourites, and relative date groups](data/screenshots/endorse_post_it.png)

![Blue Hour theme showing a favourited encouragement note and relative date groups](data/screenshots/endorse_blue_hour.png)

[Watch a note move into Favourites](data/screenshots/endorse_favourites_demo.gif)

## Build and run

Endorse requires Meson, a C compiler, EFL development libraries, `edje_cc`,
and GNU gettext tools.

```sh
meson setup build
meson compile -C build
ENDORSE_THEME_FILE="$PWD/build/data/themes/endorse.edj" build/src/bin/endorse
```

Run `meson install -C build` to install the executable, launcher, icons, and
theme under the configured prefix. If EFL is installed under `/usr/local` and
Meson cannot find it, add `/usr/local/lib/pkgconfig` to `PKG_CONFIG_PATH`.

## License

Endorse is licensed under the GNU General Public License, version 2 only.
See [COPYING](COPYING) for the full license.
