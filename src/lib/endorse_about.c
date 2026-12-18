#include "endorse.h"

static void
_endorse_about_deleted(void *data, Evas *evas EINA_UNUSED,
                       Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   app->about = NULL;
}

static void
_endorse_about_close(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   evas_object_del(app->about);
}

static void
_endorse_about_label_add(Endorse *app, Evas_Object *box, const char *text, int size)
{
   Evas_Object *label;

   label = elm_label_add(box);

   endorse_theme_label_set(app, label, text, size);
   elm_box_pack_end(box, label);
   evas_object_show(label);
}

void
endorse_about_show(Endorse *app)
{
   Evas_Object *frame, *box, *icon, *close;

   if (app->about)
      {
         elm_win_activate(app->about);
         return;
      }

   app->about = elm_win_add(app->win, "endorse-about", ELM_WIN_DIALOG_BASIC);
   if (!app->about) return;

   elm_win_title_set(app->about, _("About Endorse"));
   elm_win_autodel_set(app->about, EINA_TRUE);
   evas_object_event_callback_add(app->about, EVAS_CALLBACK_DEL, _endorse_about_deleted, app);

   frame = elm_layout_add(app->about);
   if (!endorse_theme_layout_set(frame, app->config->theme))
      {
         evas_object_del(app->about);
         return;
      }

   evas_object_size_hint_weight_set(frame, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(app->about, frame);
   endorse_theme_window_bind(app->about, frame, EINA_FALSE);
   evas_object_show(frame);

   box = elm_box_add(frame);
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(10));
   elm_object_part_content_set(frame, "endorse.content", box);
   evas_object_show(box);

   icon = elm_icon_add(box);
   if (elm_icon_standard_set(icon, "endorse") ||
       elm_image_file_set(icon, ENDORSE_ICON_FILE, NULL))
      {
         evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(84), ELM_SCALE_SIZE(84));
         elm_box_pack_end(box, icon);
         evas_object_show(icon);
      }
   else evas_object_del(icon);

   _endorse_about_label_add(app, box, "Endorse", 29);
   _endorse_about_label_add(app, box, ENDORSE_VERSION, 12);
   _endorse_about_label_add(app, box, _("Create and edit notes"), 13);
   _endorse_about_label_add(app, box, "Alastair Poole", 12);

   close = elm_button_add(box);
   elm_object_style_set(close, "endorse/paper");
   elm_object_text_set(close, _("Close"));
   evas_object_smart_callback_add(close, "clicked", _endorse_about_close, app);
   elm_box_pack_end(box, close);
   evas_object_show(close);

   evas_object_resize(app->about, ELM_SCALE_SIZE(340), ELM_SCALE_SIZE(320));
   elm_win_center(app->about, EINA_TRUE, EINA_TRUE);
   evas_object_show(app->about);

   endorse_theme_animate(frame);
   elm_object_focus_set(close, EINA_TRUE);
}
