#include "endorse.h"
#include <Ecore_Evas.h>
#include <stdlib.h>

typedef enum
{
   ENDORSE_INK,
   ENDORSE_MUTED,
   ENDORSE_PAPER,
   ENDORSE_SIDEBAR,
   ENDORSE_SIDEBAR_ALT,
   ENDORSE_BUTTON,
   ENDORSE_ACCENT,
   ENDORSE_ACCENT_INK,
   ENDORSE_EDGE,
   ENDORSE_COLOR_COUNT
} Endorse_Color;

typedef struct
{
   const char *name;
   const char *group;
   const char *heading_font;
   unsigned int colors[ENDORSE_COLOR_COUNT];
} Endorse_Theme_Info;

static const Endorse_Theme_Info _endorse_themes[ENDORSE_THEME_COUNT] = {
   [ENDORSE_THEME_DEFAULT] = { N_("Default Elementary"), "endorse/default", NULL, { 0 } },
   [ENDORSE_THEME_POST_IT] = {
      N_("Post-it"), "endorse/post-it", "Sans",
      { 0x423017, 0x735725, 0xfff8ce, 0xffecaa, 0xfff3c0, 0xffdf79, 0xf4bf40, 0x3d2b11, 0x9b7229 }
   },
   [ENDORSE_THEME_PARCHMENT] = {
      N_("Atelier"), "endorse/parchment", "Serif",
      { 0x2b3939, 0x67756f, 0xeee8db, 0xf7f2e7, 0xe2e2cf, 0xdbd2bb, 0xb35136, 0xeee8db, 0xc7bead }
   },
   [ENDORSE_THEME_BLUE_HOUR] = {
      N_("Observatory"), "endorse/blue-hour", "Monospace",
      { 0xe1ecf5, 0x879cb3, 0x101927, 0x19283c, 0x0b131f, 0x223a4b, 0x72dbd0, 0x101927, 0x32465e }
   },
   [ENDORSE_THEME_VOLTAGE] = {
      N_("Crazy Lab"), "endorse/voltage", "Monospace",
      { 0xe8d8ae, 0xa7b49c, 0x152526, 0x203334, 0x101713, 0x424d3a, 0xffa252, 0x152526, 0x5c6251 }
   },
   [ENDORSE_THEME_MIDNIGHT] = {
      N_("Midnight"), "endorse/midnight", "Sans",
      { 0xe0e9f8, 0x8e96a5, 0x131a2a, 0x1c263a, 0x101624, 0x2b3e5c, 0x7bb1ff, 0x131a2a, 0x30415b }
   }
};

static const struct
{
   const char *name;
   Endorse_Color color;
} _endorse_widget_colors[] = {
   { "/bg/normal/button", ENDORSE_BUTTON },
   { "endorse.window.surface", ENDORSE_PAPER },
   { "endorse.chrome.hover", ENDORSE_BUTTON },
   { "endorse.action.fill", ENDORSE_ACCENT },
   { "endorse.action.text", ENDORSE_ACCENT_INK },
   { "endorse.action.edge", ENDORSE_EDGE },
   { "endorse.action.hover", ENDORSE_BUTTON },
   { "endorse.button.lift", ENDORSE_SIDEBAR },
   { "endorse.action.hover.text", ENDORSE_INK },
   { "/bg/pressed/button", ENDORSE_ACCENT },
   { "/bg/disabled/button", ENDORSE_SIDEBAR },
   { "/fg/normal/button", ENDORSE_INK },
   { "/fg/pressed/button", ENDORSE_ACCENT_INK },
   { "/fg/disabled/button", ENDORSE_MUTED },
   { "/fg/normal/icon", ENDORSE_INK },
   { "/bg/normal/entry", ENDORSE_PAPER },
   { "/bg/normal/entry/selection", ENDORSE_BUTTON },
   { "/bg/selected/entry/focus", ENDORSE_EDGE },
   { "/fg/normal/entry/text", ENDORSE_INK },
   { "/fg/normal/entry/text/guide", ENDORSE_MUTED },
   { "/fg/disabled/entry/text", ENDORSE_MUTED },
   { "/fg/disabled/entry/text/guide", ENDORSE_MUTED },
   { "/fg/normal/entry/cursor", ENDORSE_INK },
   { "/bg/normal/list", ENDORSE_SIDEBAR },
   { "/bg-alt/normal/list", ENDORSE_SIDEBAR },
   { "/bg/normal/list/item", ENDORSE_SIDEBAR },
   { "/fg/normal/list/group", ENDORSE_INK },
   { "/bg-alt/normal/list/item", ENDORSE_SIDEBAR_ALT },
   { "/bg/selected/list/item", ENDORSE_ACCENT },
   { "/fg/normal/list/item", ENDORSE_INK },
   { "/fg/disabled/list/item/sub", ENDORSE_MUTED },
   { "/fg/selected/list/item", ENDORSE_ACCENT_INK },
   { "/fg/selected/list/item/sub", ENDORSE_ACCENT_INK },
   { "/bg/normal/menu/base", ENDORSE_PAPER },
   { "/bg/selected/menu/item/base", ENDORSE_ACCENT },
   { "/fg/normal/menu/item/text", ENDORSE_INK },
   { "/fg/normal/menu/item/arrow", ENDORSE_MUTED },
   { "/fg/selected/menu/item/text", ENDORSE_ACCENT_INK },
   { "/fg/selected/menu/item/arrow", ENDORSE_ACCENT_INK },
   { "/fg/normal/separator/menu", ENDORSE_EDGE },
   { "/bg/normal/popup/base", ENDORSE_PAPER },
   { "/fg/normal/popup/text", ENDORSE_INK },
   { "/fg/normal/popup/text/title", ENDORSE_INK },
   { "/fg/normal/panes/handle", ENDORSE_EDGE },
   { "/fg/normal/panes/flush", ENDORSE_EDGE },
   { "/fg/pressed/panes/handle", ENDORSE_ACCENT },
   { "/bg/normal/scroller/base", ENDORSE_PAPER },
   { "/fg/normal/scroller/bar/vertical", ENDORSE_EDGE },
   { "/fg/normal/scroller/bar/horizontal", ENDORSE_EDGE },
   { "/fg/pressed/scroller/bar/vertical", ENDORSE_ACCENT },
   { "/fg/pressed/scroller/bar/horizontal", ENDORSE_ACCENT }
};

static Endorse_Theme
_endorse_theme_valid(Endorse_Theme theme)
{
   switch (theme)
     {
      case ENDORSE_THEME_POST_IT:
      case ENDORSE_THEME_BLUE_HOUR:
      case ENDORSE_THEME_MIDNIGHT:
      case ENDORSE_THEME_PARCHMENT:
      case ENDORSE_THEME_VOLTAGE:
        return theme;
      default:
        return ENDORSE_THEME_DEFAULT;
     }
}

static const char *
_endorse_theme_file_get(void)
{
   const char *file;

   file = getenv("ENDORSE_THEME_FILE");

   return file ? file : ENDORSE_DATA_DIR "/themes/endorse.edj";
}

Eina_Bool
endorse_theme_icon_set(Evas_Object *icon, const char *name)
{
   return elm_layout_file_set(icon, _endorse_theme_file_get(),
                              eina_slstr_printf("endorse/icon/%s", name));
}

const char *
endorse_theme_name_get(Endorse_Theme theme)
{
   return _(_endorse_themes[_endorse_theme_valid(theme)].name);
}

Evas_Object *
endorse_theme_swatch_add(Evas_Object *parent, Endorse_Theme theme)
{
   unsigned int rgb = 0x717b86;
   Evas_Object *swatch = evas_object_rectangle_add(evas_object_evas_get(parent));
   int size = ELM_SCALE_SIZE(10);

   theme = _endorse_theme_valid(theme);
   if (theme != ENDORSE_THEME_DEFAULT)
     rgb = _endorse_themes[theme].colors[theme == ENDORSE_THEME_PARCHMENT ?
                                         ENDORSE_SIDEBAR_ALT : ENDORSE_ACCENT];
   evas_object_color_set(swatch, rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
   evas_object_size_hint_min_set(swatch, size, size);
   evas_object_size_hint_max_set(swatch, size, size);
   evas_object_show(swatch);
   return swatch;
}

void
endorse_theme_label_set(Endorse *app, Evas_Object *label, const char *text, int size)
{
   const Endorse_Theme_Info *info;
   char *escaped;

   info = &_endorse_themes[_endorse_theme_valid(app->config->theme)];
   escaped = elm_entry_utf8_to_markup(text);

   if (app->config->theme == ENDORSE_THEME_DEFAULT)
      elm_object_text_set(label, escaped ? escaped : "");
   else elm_object_text_set(label, eina_slstr_printf("<font=%s font_size=%d color=#%06x><b>%s</b></font>",
                                              info->heading_font, size, info->colors[ENDORSE_INK],
                                              escaped ? escaped : ""));

   free(escaped);
}

static void
_endorse_theme_entry_colors_refresh(Evas_Object *entry)
{
   Evas_Object *textblock = elm_entry_textblock_get(entry);
   Evas_Object *edje;

   if (!textblock) return;
   edje = evas_object_smart_parent_get(textblock);
   if (!edje) return;

   /* Edje invalidates cached text styles on text class changes. */
   if (edje_object_text_class_set(edje, "entry_text", NULL, 0))
      edje_object_text_class_del(edje, "entry_text");
   if (edje_object_text_class_set(edje, "entry_guide_text", NULL, 0))
      edje_object_text_class_del(edje, "entry_guide_text");
   edje_object_calc_force(edje);
}

void
endorse_theme_entry_set(Endorse *app, Evas_Object *entry, Eina_Bool bold)
{
   const Endorse_Theme_Info *info;

   info = &_endorse_themes[_endorse_theme_valid(app->config->theme)];

   /* Entry textblocks cache their resolved Edje colors until their style is reapplied. */
   if (elm_entry_text_style_user_peek(entry)) elm_entry_text_style_user_pop(entry);
   if (app->config->theme == ENDORSE_THEME_DEFAULT)
      {
         _endorse_theme_entry_colors_refresh(entry);
         return;
      }
   elm_entry_text_style_user_push(entry,
      eina_slstr_printf("DEFAULT='%scolor=#%06x'", bold ? "font_weight=bold " : "",
                        info->colors[ENDORSE_INK]));
}

void
endorse_theme_editor_set(Endorse *app)
{
   endorse_theme_entry_set(app, app->title, EINA_TRUE);
   endorse_theme_entry_set(app, app->description, EINA_FALSE);
}

Eina_Bool
endorse_theme_layout_set(Evas_Object *layout, Endorse_Theme theme)
{
   const char *file;
   const char *group;
   Evas_Object *background, *header, *header_events, *content;
   Eina_Bool loaded;

   file = _endorse_theme_file_get();
   group = _endorse_themes[_endorse_theme_valid(theme)].group;

   if (!edje_file_group_exists(file, group)) return EINA_FALSE;

   background = edje_object_part_exists(elm_layout_edje_get(layout), "endorse.background") ?
                elm_object_part_content_unset(layout, "endorse.background") : NULL;
   header = edje_object_part_exists(elm_layout_edje_get(layout), "endorse.header") ?
            elm_object_part_content_unset(layout, "endorse.header") : NULL;
   header_events = edje_object_part_exists(elm_layout_edje_get(layout), "endorse.header.events") ?
                   elm_object_part_content_unset(layout, "endorse.header.events") : NULL;
   content = elm_object_part_content_unset(layout, "endorse.content");

   loaded = elm_layout_file_set(layout, file, group);
   if (edje_object_part_exists(elm_layout_edje_get(layout), "endorse.background"))
      {
         if (!background) background = elm_bg_add(layout);
         if (background)
            {
               elm_object_part_content_set(layout, "endorse.background", background);
               evas_object_show(background);
            }
      }
   else if (background) evas_object_del(background);
   if (header_events)
      {
         elm_layout_content_set(layout, "endorse.header.events", header_events);
         evas_object_pass_events_set(header_events, theme == ENDORSE_THEME_DEFAULT);
      }
   if (header) elm_object_part_content_set(layout, "endorse.header", header);
   if (content) elm_object_part_content_set(layout, "endorse.content", content);

   return loaded;
}

void
endorse_theme_animate(Evas_Object *frame)
{
   elm_layout_signal_emit(frame, "endorse,note,opened", "endorse");
}

static void
_endorse_shadow_update(void *data EINA_UNUSED, Evas *canvas, Evas_Object *frame,
                       void *event EINA_UNUSED)
{
   Ecore_Evas *surface;
   Evas_Object *edje;
   Evas_Coord x, y, width, height, body_width, body_height;

   surface = ecore_evas_ecore_evas_get(canvas);
   edje = elm_layout_edje_get(frame);

   if (!surface) return;

   edje_object_calc_force(edje);
   evas_object_geometry_get(edje, NULL, NULL, &width, &height);

   if (edje_object_part_geometry_get(edje, "endorse.body", &x, &y, &body_width, &body_height) &&
       x >= 0 && y >= 0 && body_width > 0 && body_height > 0 &&
       width >= x + body_width && height >= y + body_height)
      ecore_evas_shadow_geometry_set(surface, x, width - x - body_width,
                                    y, height - y - body_height);
}

void
endorse_theme_window_state_set(Evas_Object *window, Evas_Object *frame, Eina_Bool custom_controls)
{
   Evas_Object *edje;
   Eina_Bool has_shadow, borderless;
   Evas *canvas;
   Ecore_Evas *surface;

   edje = elm_layout_edje_get(frame);
   has_shadow = edje_object_part_exists(edje, "endorse.shadow");
   canvas = evas_object_evas_get(frame);
   surface = ecore_evas_ecore_evas_get(canvas);
   borderless = custom_controls || has_shadow;

   if (elm_win_alpha_get(window) != borderless)
      elm_win_alpha_set(window, borderless);
   if (elm_win_borderless_get(window) != borderless)
      elm_win_borderless_set(window, borderless);
   if (has_shadow)
      {
         elm_layout_signal_emit(frame, (elm_win_maximized_get(window) || elm_win_fullscreen_get(window)) ?
                                "endorse,maximized" : "endorse,restored", "endorse");
         edje_object_message_signal_process(edje);
         _endorse_shadow_update(NULL, canvas, frame, NULL);
      }
   else if (surface) ecore_evas_shadow_geometry_set(surface, 0, 0, 0, 0);
}

void
endorse_theme_window_bind(Evas_Object *window, Evas_Object *frame, Eina_Bool custom_controls)
{
   evas_object_event_callback_add(frame, EVAS_CALLBACK_RESIZE, _endorse_shadow_update, NULL);
   endorse_theme_window_state_set(window, frame, custom_controls);
}

static void
_endorse_theme_colors_apply(const Endorse_Theme_Info *info)
{
   unsigned int i, color;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_endorse_widget_colors); ++i)
      {
         color = info->colors[_endorse_widget_colors[i].color];
         edje_color_class_set(_endorse_widget_colors[i].name,
                              color >> 16, (color >> 8) & 255, color & 255, 255,
                              255, 255, 255, 255, 255, 255, 255, 255);
      }

   color = info->colors[ENDORSE_SIDEBAR];
   edje_color_class_set("/bg/normal/list/group", (color >> 16) * 7 / 8,
                        ((color >> 8) & 255) * 7 / 8, (color & 255) * 7 / 8, 255,
                        255, 255, 255, 255, 255, 255, 255, 255);
}

Eina_Bool
endorse_theme_config_changed(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app = data;

   /* Elementary replaces the shared widget color classes on palette reload. */
   if (app->config->theme != ENDORSE_THEME_DEFAULT)
      _endorse_theme_colors_apply(&_endorse_themes[_endorse_theme_valid(app->config->theme)]);
   endorse_theme_editor_set(app);
   if (app->shuffle)
      {
         endorse_theme_entry_set(app, app->shuffle_title, EINA_TRUE);
         endorse_theme_entry_set(app, app->shuffle_description, EINA_FALSE);
      }

   return ECORE_CALLBACK_PASS_ON;
}

Eina_Bool
endorse_theme_set(Endorse *app, Endorse_Theme theme)
{
   Eina_Bool was_default, use_default;

   theme = _endorse_theme_valid(theme);
   if (!endorse_theme_layout_set(app->frame, theme)) return EINA_FALSE;

   was_default = app->config->theme == ENDORSE_THEME_DEFAULT;
   use_default = theme == ENDORSE_THEME_DEFAULT;
   if (use_default && app->title && !was_default)
      {
         for (unsigned int i = 0; i < EINA_C_ARRAY_LENGTH(_endorse_widget_colors); ++i)
            edje_color_class_del(_endorse_widget_colors[i].name);
         edje_color_class_del("/bg/normal/list/group");
         elm_config_palette_set(elm_config_palette_get());
         elm_theme_extension_del(NULL, _endorse_theme_file_get());
      }
   else if (!use_default)
      {
         if (!app->title || was_default)
            elm_theme_extension_add(NULL, _endorse_theme_file_get());
         _endorse_theme_colors_apply(&_endorse_themes[theme]);
      }

   if (app->title) endorse_theme_window_state_set(app->win, app->frame, !use_default);

   if (app->window_buttons && use_default != was_default)
      {
         if (use_default)
            {
               evas_object_hide(app->window_buttons);
               elm_box_unpack(app->header_bar, app->window_buttons);
            }
         else
            {
               elm_box_pack_end(app->header_bar, app->window_buttons);
               evas_object_show(app->window_buttons);
            }
      }

   app->config->theme = theme;
   if (app->title && app->description)
      {
         endorse_theme_editor_set(app);
         endorse_theme_animate(app->frame);
      }
   if (app->status)
      {
         char *status = elm_entry_markup_to_utf8(elm_object_text_get(app->status));
         endorse_theme_label_set(app, app->status, status ? status : "", 11);
         free(status);
      }
   if (app->sidebar_label) endorse_theme_label_set(app, app->sidebar_label, _("Notes"), 15);
   if (app->grip) endorse_theme_label_set(app, app->grip, "◢", 11);

   if (app->shuffle) endorse_shuffle_theme_apply(app);
   if (app->about)
      {
         evas_object_del(app->about);
         endorse_about_show(app);
      }

   return EINA_TRUE;
}
