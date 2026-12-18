#include "endorse.h"
#include <stdlib.h>

static const Endorse_Note *
_endorse_shuffle_pick(const Endorse *app)
{
   const Eina_List *iterator;
   const Endorse_Note *note;
   unsigned int count, previous, index;

   count = eina_list_count(app->config->notes);
   previous = 0;

   if (count <= 1) return eina_list_data_get(app->config->notes);

   EINA_LIST_FOREACH(app->config->notes, iterator, note)
      {
         if (note->id == app->last_shuffled) break;
         ++previous;
      }

   index = (unsigned int)rand() % (count - (previous < count));
   if (previous < count && index >= previous) ++index;

   return eina_list_nth(app->config->notes, index);
}

static void
_endorse_shuffle_deleted(void *data, Evas *canvas EINA_UNUSED,
                         Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   app->shuffle = NULL;
   app->shuffle_frame = NULL;
   app->shuffle_title = NULL;
   app->shuffle_description = NULL;
}

static void
_endorse_shuffle_close(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   evas_object_del(app->shuffle);
}

static void
_endorse_shuffle_again(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   endorse_shuffle_show(data);
}

static void
_endorse_shuffle_drag(void *data, Evas *canvas EINA_UNUSED,
                      Evas_Object *object EINA_UNUSED, void *event)
{
   Endorse *app;
   Evas_Event_Mouse_Down *mouse;

   app = data;
   mouse = event;

   if (mouse->button == 1) elm_win_move_resize_start(app->shuffle, ELM_WIN_MOVE_RESIZE_MOVE);
}

static Evas_Object *
_endorse_shuffle_entry(Evas_Object *box, Eina_Bool title)
{
   Evas_Object *entry;

   entry = elm_entry_add(box);

   elm_entry_single_line_set(entry, title);
   elm_entry_scrollable_set(entry, EINA_TRUE);
   elm_entry_editable_set(entry, EINA_FALSE);

   evas_object_size_hint_weight_set(entry, EVAS_HINT_EXPAND, title ? 0 : EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(box, entry);
   evas_object_show(entry);

   return entry;
}

static void
_endorse_shuffle_button(Endorse *app, Evas_Object *box, const char *label,
                        const char *style, Evas_Smart_Cb callback)
{
   Evas_Object *button;

   button = elm_button_add(box);

   elm_object_style_set(button, style);
   elm_object_text_set(button, label);
   evas_object_smart_callback_add(button, "clicked", callback, app);
   elm_box_pack_end(box, button);
   evas_object_show(button);
}

static Eina_Bool
_endorse_shuffle_window_add(Endorse *app)
{
   Evas_Object *box, *header, *buttons;

   app->shuffle = elm_win_add(app->win, "endorse-shuffle", ELM_WIN_DIALOG_BASIC);
   if (!app->shuffle) return EINA_FALSE;

   elm_win_title_set(app->shuffle, _("Random note"));
   elm_win_autodel_set(app->shuffle, EINA_TRUE);
   evas_object_event_callback_add(app->shuffle, EVAS_CALLBACK_DEL, _endorse_shuffle_deleted, app);

   app->shuffle_frame = elm_layout_add(app->shuffle);
   if (!endorse_theme_layout_set(app->shuffle_frame, app->config->theme))
      {
         evas_object_del(app->shuffle);
         return EINA_FALSE;
      }

   evas_object_size_hint_weight_set(app->shuffle_frame, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   elm_win_resize_object_add(app->shuffle, app->shuffle_frame);
   endorse_theme_window_bind(app->shuffle, app->shuffle_frame, EINA_FALSE);
   evas_object_show(app->shuffle_frame);

   header = elm_label_add(app->shuffle_frame);
   evas_object_data_set(app->shuffle_frame, "endorse.shuffle.header", header);
   endorse_theme_label_set(app, header, _("Random note"), 16);
   evas_object_event_callback_add(header, EVAS_CALLBACK_MOUSE_DOWN, _endorse_shuffle_drag, app);

   box = elm_box_add(app->shuffle_frame);
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(8));
   elm_object_part_content_set(app->shuffle_frame, "endorse.content", box);
   if (!elm_layout_content_set(app->shuffle_frame, "endorse.header", header))
      elm_box_pack_end(box, header);
   evas_object_show(header);
   evas_object_show(box);

   app->shuffle_title = _endorse_shuffle_entry(box, EINA_TRUE);
   app->shuffle_description = _endorse_shuffle_entry(box, EINA_FALSE);

   endorse_theme_entry_set(app, app->shuffle_title, EINA_TRUE);
   endorse_theme_entry_set(app, app->shuffle_description, EINA_FALSE);

   buttons = elm_box_add(box);
   elm_box_horizontal_set(buttons, EINA_TRUE);
   elm_box_padding_set(buttons, ELM_SCALE_SIZE(8), 0);
   evas_object_size_hint_padding_set(buttons, 0, 0, 0, ELM_SCALE_SIZE(16));
   elm_box_pack_end(box, buttons);
   evas_object_show(buttons);
   _endorse_shuffle_button(app, buttons, _("Shuffle again"), "endorse/action", _endorse_shuffle_again);
   _endorse_shuffle_button(app, buttons, _("Close"), "endorse/paper", _endorse_shuffle_close);

   evas_object_resize(app->shuffle, ELM_SCALE_SIZE(460), ELM_SCALE_SIZE(325));
   elm_win_center(app->shuffle, EINA_TRUE, EINA_TRUE);

   return EINA_TRUE;
}

static void
_endorse_shuffle_text_set(Evas_Object *entry, const char *text)
{
   char *markup;

   markup = elm_entry_utf8_to_markup(text);

   elm_entry_entry_set(entry, markup);
   elm_entry_cursor_begin_set(entry);
   free(markup);
}

Eina_Bool
endorse_shuffle_show(Endorse *app)
{
   const Endorse_Note *note;

   note = _endorse_shuffle_pick(app);

   if (!note && !app->shuffle) return EINA_FALSE;
   if (!app->shuffle && !_endorse_shuffle_window_add(app)) return EINA_FALSE;
   if (note)
      {
         app->last_shuffled = note->id;
         _endorse_shuffle_text_set(app->shuffle_title,
                                   note->title && *note->title ? note->title : _("Untitled"));
         _endorse_shuffle_text_set(app->shuffle_description, note->description ? note->description : "");
      }
   else
      {
         _endorse_shuffle_text_set(app->shuffle_title, "");
         _endorse_shuffle_text_set(app->shuffle_description, _("Create a note before shuffling."));
      }
   evas_object_show(app->shuffle);
   elm_win_activate(app->shuffle);
   endorse_theme_animate(app->shuffle_frame);

   return EINA_TRUE;
}

void
endorse_shuffle_theme_apply(Endorse *app)
{
   Evas_Object *header;

   header = evas_object_data_get(app->shuffle_frame, "endorse.shuffle.header");

   if (!endorse_theme_layout_set(app->shuffle_frame, app->config->theme)) return;
   endorse_theme_window_state_set(app->shuffle, app->shuffle_frame, EINA_FALSE);
   endorse_theme_label_set(app, header, _("Random note"), 16);

   endorse_theme_entry_set(app, app->shuffle_title, EINA_TRUE);
   endorse_theme_entry_set(app, app->shuffle_description, EINA_FALSE);
   endorse_theme_animate(app->shuffle_frame);
}
