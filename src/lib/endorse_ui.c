#include "endorse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef enum
{
   ENDORSE_GROUP_FAVOURITES,
   ENDORSE_GROUP_TODAY,
   ENDORSE_GROUP_YESTERDAY,
   ENDORSE_GROUP_WEEK,
   ENDORSE_GROUP_MONTH,
   ENDORSE_GROUP_OLDER,
   ENDORSE_GROUP_COUNT
} Endorse_Note_Group;

static const char *const _endorse_group_names[] = {
   N_("Favourites"), N_("Today"), N_("Yesterday"), N_("Previous 7 Days"),
   N_("Previous 30 Days"), N_("Older")
};

static void _endorse_list_rebuild(Endorse *app, Endorse_Note *target);

static time_t
_endorse_calendar_day(struct tm date)
{
   /* Compare local calendar dates without counting the hours lost or gained at DST. */
   date.tm_hour = 0;
   date.tm_min = 0;
   date.tm_sec = 0;
   return timegm(&date);
}

static time_t
_endorse_today(void)
{
   time_t now;
   struct tm date;

   now = time(NULL);
   if (!localtime_r(&now, &date)) return now;

   return _endorse_calendar_day(date);
}

static long
_endorse_days_since(time_t today, struct tm date)
{
   return (long)(difftime(today, _endorse_calendar_day(date)) / 86400.0);
}

static Endorse_Note_Group
_endorse_note_group(const Endorse_Note *note, time_t today)
{
   time_t stamp;
   struct tm date;
   long days;

   if (note->favourite) return ENDORSE_GROUP_FAVOURITES;

   stamp = note->modified;
   if (!localtime_r(&stamp, &date)) return ENDORSE_GROUP_OLDER;
   days = _endorse_days_since(today, date);

   if (days <= 0) return ENDORSE_GROUP_TODAY;
   if (days == 1) return ENDORSE_GROUP_YESTERDAY;
   if (days <= 7) return ENDORSE_GROUP_WEEK;
   if (days <= 30) return ENDORSE_GROUP_MONTH;

   return ENDORSE_GROUP_OLDER;
}

static char *
_endorse_note_relative_date(const Endorse_Note *note, time_t today)
{
   time_t stamp;
   struct tm local;
   long days;
   unsigned long count;
   const char *format;
   char date[128];

   stamp = note->modified;
   if (!localtime_r(&stamp, &local)) return NULL;
   days = _endorse_days_since(today, local);

   if (days <= 0)
      {
         /* Translators: strftime formats for the local time today and a future date. */
         if (!strftime(date, sizeof(date), days == 0 ? _("%X") : _("%x"), &local))
            return NULL;
      }
   else if (days == 1)
      return elm_entry_utf8_to_markup(_("Yesterday"));
   else
      {
         if (days < 31)
            {
               count = days;
               format = ngettext("%lu day ago", "%lu days ago", count);
            }
         else if (days < 365)
            {
               count = days / 30;
               format = ngettext("%lu month ago", "%lu months ago", count);
            }
         else
            {
               count = days / 365;
               format = ngettext("%lu year ago", "%lu years ago", count);
            }

         snprintf(date, sizeof(date), format, count);
      }

   return elm_entry_utf8_to_markup(date);
}

static const char *
_endorse_note_title(const Endorse_Note *note)
{
   return note->title && *note->title ? note->title : _("Untitled");
}

/* The Clarity theme has native window decorations: no resize grip, and the footer row
 * only takes space while there is a status message to show. */
void
endorse_ui_footer_update(Endorse *app)
{
   Eina_Bool clarity, show;

   if (!app->footer || !app->root) return;
   clarity = app->config->theme == ENDORSE_THEME_CLARITY;
   if (app->grip)
      {
         if (clarity) evas_object_hide(app->grip);
         else evas_object_show(app->grip);
      }
   show = !clarity || app->status_shown;
   if (show == app->footer_shown) return;
   app->footer_shown = show;
   if (show)
      {
         elm_box_pack_end(app->root, app->footer);
         evas_object_show(app->footer);
      }
   else
      {
         elm_box_unpack(app->root, app->footer);
         evas_object_hide(app->footer);
      }
}

static void
_endorse_status_set(Endorse *app, const char *message)
{
   endorse_theme_label_set(app, app->status, message, 11);
   app->status_shown = message && *message;
   endorse_ui_footer_update(app);
}

static Eina_Bool
_endorse_save(Endorse *app)
{
   Eina_List *iterator;
   Endorse_Note *note;

   app->dirty = EINA_FALSE;
   EINA_LIST_FOREACH(app->config->notes, iterator, note)
      if (note->dirty && !endorse_note_save(note)) app->dirty = EINA_TRUE;

   _endorse_status_set(app, app->dirty ? _("Could not save changes.") : "");

   return !app->dirty;
}

static Eina_Bool
_endorse_autosave(void *data)
{
   Endorse *app;

   app = data;

   app->save_timer = NULL;
   if (app->list_needs_sort) _endorse_list_rebuild(app, app->selected);

   if (!_endorse_save(app)) app->save_timer = ecore_timer_add(3.0, _endorse_autosave, app);

   return ECORE_CALLBACK_CANCEL;
}

static void
_endorse_favourite_update(Endorse *app)
{
   Eina_Bool favourite = app->selected && app->selected->favourite;
   const char *label = favourite ? _("Remove from Favourites") : _("Add to Favourites");

   if (endorse_theme_icon_set(app->favourite_icon, favourite ? "favourite" : "favourite-empty"))
      {
         elm_object_text_set(app->favourite_button, NULL);
         if (!elm_object_part_content_get(app->favourite_button, "icon"))
            elm_object_part_content_set(app->favourite_button, "icon", app->favourite_icon);
      }
   else elm_object_text_set(app->favourite_button, favourite ? "★" : "☆");

   elm_object_tooltip_text_set(app->favourite_button, label);
   elm_object_access_info_set(app->favourite_button, label);
   elm_object_disabled_set(app->favourite_button, !app->selected);
}

/* TASKS-LIST: task-list notes (checks, subtasks, progress) */
typedef struct
{
   Endorse *app;
   Endorse_Task *task;   /* the task this widget acts on (parent for "add subtask") */
   Endorse_Task *parent; /* parent task when the widget belongs to a subtask */
} Endorse_Task_Ref;

static void
_endorse_task_ref_free(void *data, Evas *canvas EINA_UNUSED, Evas_Object *object EINA_UNUSED,
                       void *event EINA_UNUSED)
{
   free(data);
}

static Endorse_Task_Ref *
_endorse_task_ref(Evas_Object *owner, Endorse *app, Endorse_Task *task, Endorse_Task *parent)
{
   Endorse_Task_Ref *ref;

   ref = calloc(1, sizeof(*ref));
   if (!ref) return NULL;
   ref->app = app;
   ref->task = task;
   ref->parent = parent;
   evas_object_event_callback_add(owner, EVAS_CALLBACK_DEL, _endorse_task_ref_free, ref);
   return ref;
}

static void
_endorse_tasks_count(const Eina_List *tasks, int *done, int *total)
{
   const Eina_List *iterator;
   const Endorse_Task *task;

   *done = 0;
   *total = 0;
   EINA_LIST_FOREACH(tasks, iterator, task)
      {
         ++*total;
         if (task->done) ++*done;
      }
}

static char *
_endorse_tasks_summary(const Eina_List *tasks)
{
   int done, total;
   char text[128];

   _endorse_tasks_count(tasks, &done, &total);
   /* Translators: %d are the completed and total number of tasks. */
   snprintf(text, sizeof(text), _("Completed: %d / %d"), done, total);
   return strdup(text);
}

static void _endorse_tasks_rebuild(Endorse *app);

static Eina_Bool
_endorse_tasks_rebuild_job(void *data)
{
   Endorse *app = data;

   app->tasks_job = NULL;
   _endorse_tasks_rebuild(app);
   return ECORE_CALLBACK_CANCEL;
}

/* Widgets cannot be deleted from their own callbacks: rebuild on the next idle turn. */
static void
_endorse_tasks_rebuild_later(Endorse *app)
{
   if (!app->tasks_job) app->tasks_job = ecore_idler_add(_endorse_tasks_rebuild_job, app);
}

static void
_endorse_task_text_changed(void *data, Evas_Object *entry, void *event EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;
   char *value;

   if (!ref->task) return;
   value = elm_entry_markup_to_utf8(elm_entry_entry_get(entry));
   if (!value) return;
   free(ref->task->text);
   ref->task->text = value;
   endorse_ui_note_touched(ref->app);
}

/* TASKS-ANIM: smooth check/uncheck animation (check pop, text fade, delayed re-sort). */
typedef struct
{
   Evas_Object *obj;
   Ecore_Animator *animator;
   int from, to;
} Endorse_Fade;

static void
_endorse_fade_del(void *data, Evas *evas EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse_Fade *fade = data;

   if (fade->animator) ecore_animator_del(fade->animator);
   free(fade);
}

static void
_endorse_fade_set(Evas_Object *obj, int alpha)
{
   evas_object_color_set(obj, alpha, alpha, alpha, alpha);
}

static Eina_Bool
_endorse_fade_tick(void *data, double pos)
{
   Endorse_Fade *fade = data;
   double eased = ecore_animator_pos_map(pos, ECORE_POS_MAP_DECELERATE, 0, 0);

   if (pos >= 1.0)
      {
         _endorse_fade_set(fade->obj, fade->to);
         fade->animator = NULL;
         return ECORE_CALLBACK_CANCEL;
      }
   _endorse_fade_set(fade->obj, fade->from + (int)((fade->to - fade->from) * eased));
   return ECORE_CALLBACK_RENEW;
}

static void
_endorse_fade(Evas_Object *obj, int from, int to, double seconds)
{
   Endorse_Fade *fade = evas_object_data_get(obj, "endorse.fade");

   if (!fade)
      {
         fade = calloc(1, sizeof(Endorse_Fade));
         if (!fade) return;
         fade->obj = obj;
         evas_object_data_set(obj, "endorse.fade", fade);
         evas_object_event_callback_add(obj, EVAS_CALLBACK_DEL, _endorse_fade_del, fade);
      }
   if (fade->animator) ecore_animator_del(fade->animator);
   fade->from = from;
   fade->to = to;
   _endorse_fade_set(obj, from);
   fade->animator = ecore_animator_timeline_add(seconds, _endorse_fade_tick, fade);
}

static void
_endorse_task_animate_text(Endorse *app, Evas_Object *check, Eina_Bool done)
{
   Evas_Object *entry = evas_object_data_get(check, "endorse.task.entry.of");

   if (!entry) return;
   endorse_theme_entry_extra_set(app, entry, done ? "strikethrough=on strikethrough_color=#8c8c8c " : NULL);
   _endorse_fade(entry, done ? 255 : 150, done ? 150 : 255, 0.25);
}

static Eina_Bool
_endorse_tasks_delayed_cb(void *data)
{
   Endorse *app = data;

   if (!app->tasks_view) return ECORE_CALLBACK_CANCEL;
   evas_object_data_del(app->tasks_view, "endorse.tasks.timer");
   evas_object_data_set(app->tasks_view, "endorse.tasks.fade", app);
   _endorse_tasks_rebuild(app);
   return ECORE_CALLBACK_CANCEL;
}

/* Let the animation play, then re-sort (completed last) with a soft fade-in. */
static void
_endorse_tasks_rebuild_delayed(Endorse *app)
{
   Ecore_Timer *timer;

   if (!app->tasks_view) return;
   timer = evas_object_data_get(app->tasks_view, "endorse.tasks.timer");
   if (timer) ecore_timer_del(timer);
   evas_object_data_set(app->tasks_view, "endorse.tasks.timer",
                        ecore_timer_add(0.4, _endorse_tasks_delayed_cb, app));
}

/* Enter inside a (wrapping) task field means "accept", not a new line. */
static void
_endorse_task_newline(void *data EINA_UNUSED, Evas_Object *entry, void *event EINA_UNUSED)
{
   const char *markup = elm_entry_entry_get(entry);
   Eina_Strbuf *clean;
   Eina_Bool found = EINA_FALSE;
   char *result;

   if (!markup) return;
   clean = eina_strbuf_new();
   while (*markup)
      {
         if (!strncmp(markup, "<br/>", 5)) { markup += 5; found = EINA_TRUE; continue; }
         if (!strncmp(markup, "<br>", 4)) { markup += 4; found = EINA_TRUE; continue; }
         if (!strncmp(markup, "<ps/>", 5)) { markup += 5; found = EINA_TRUE; continue; }
         eina_strbuf_append_char(clean, *markup++);
      }
   if (found)
      {
         result = eina_strbuf_string_steal(clean);
         elm_entry_entry_set(entry, result);
         elm_entry_cursor_end_set(entry);
         free(result);
         evas_object_smart_callback_call(entry, "activated", NULL);
      }
   eina_strbuf_free(clean);
}

/* TASKS-SYNC: a task and its subtasks stay consistent (checking or unchecking a task
 * does the same to its subtasks; completing every subtask completes the task). */
static void
_endorse_task_propagate(const Endorse_Task_Ref *ref)
{
   Eina_List *iterator;
   Endorse_Task *sub;
   Eina_Bool all;

   if (!ref->parent)
      {
         EINA_LIST_FOREACH(ref->task->subtasks, iterator, sub) sub->done = ref->task->done;
         return;
      }
   if (!ref->task->done)
      {
         ref->parent->done = EINA_FALSE;
         return;
      }
   all = EINA_TRUE;
   EINA_LIST_FOREACH(ref->parent->subtasks, iterator, sub)
      if (!sub->done) all = EINA_FALSE;
   if (all) ref->parent->done = EINA_TRUE;
}

static void
_endorse_task_done_changed(void *data, Evas_Object *check, void *event EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;
   Eina_List *iterator;
   Endorse_Task *sub;

   if (!ref->task) return;
   ref->task->done = elm_check_state_get(check);
   _endorse_task_propagate(ref);
   endorse_ui_note_touched(ref->app);
   _endorse_tasks_rebuild_later(ref->app);
}

static void
_endorse_task_check_clicked(void *data, Evas_Object *check,
                            const char *emission EINA_UNUSED, const char *source EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;
   Eina_List *iterator;
   Endorse_Task *sub;

   if (!ref->task) return;
   ref->task->done = !ref->task->done;
   /* TASKS-FIX: subtask reopening is handled in the propagate helper. */
   _endorse_task_propagate(ref);
   elm_layout_signal_emit(check, ref->task->done ? "endorse,check,on" : "endorse,check,off", "endorse");
   _endorse_task_animate_text(ref->app, check, ref->task->done);
   endorse_ui_note_touched(ref->app);
   _endorse_tasks_rebuild_delayed(ref->app);
}

static void
_endorse_task_delete_clicked(void *data, Evas_Object *button EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;
   Endorse_Task *task = ref->task;

   if (!task || !ref->app->selected) return;
   ref->task = NULL;
   if (ref->parent) ref->parent->subtasks = eina_list_remove(ref->parent->subtasks, task);
   else ref->app->selected->tasks = eina_list_remove(ref->app->selected->tasks, task);
   endorse_task_free(task);
   endorse_ui_note_touched(ref->app);
   _endorse_tasks_rebuild_later(ref->app);
}

static void
_endorse_task_add_activated(void *data, Evas_Object *entry, void *event EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;
   Endorse *app = ref->app;
   Endorse_Task *task;
   char *text, *start, *end;

   if (!app->selected || app->selected->kind != ENDORSE_NOTE_TASKS) return;
   text = elm_entry_markup_to_utf8(elm_entry_entry_get(entry));
   if (!text) return;
   start = text;
   while (*start == ' ' || *start == '\t') ++start;
   end = start + strlen(start);
   while (end > start && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\n')) *--end = '\0';
   if (!*start)
      {
         free(text);
         return;
      }

   task = endorse_task_new(start);
   free(text);
   if (!task) return;
   if (ref->task) ref->task->subtasks = eina_list_append(ref->task->subtasks, task);
   else app->selected->tasks = eina_list_append(app->selected->tasks, task);

   elm_entry_entry_set(entry, "");
   if (ref->task) evas_object_data_set(app->tasks_view, "endorse.tasks.focus", ref->task);
   else elm_object_focus_set(entry, EINA_TRUE);
   endorse_ui_note_touched(app);
   _endorse_tasks_rebuild_later(app);
}

/* TASKS-SCROLL / TASKS-SMOOTH: task fields do not scroll, so the wheel reaches the list natively. */

static Evas_Object *
_endorse_task_entry(Endorse *app, Evas_Object *parent, const char *text, Eina_Bool done)
{
   Evas_Object *entry;
   char *markup;

   entry = elm_entry_add(parent);
   /* Long text wraps onto the next line; no inner scrolling. */
   elm_entry_single_line_set(entry, EINA_FALSE);
   elm_entry_scrollable_set(entry, EINA_FALSE);
   elm_entry_line_wrap_set(entry, ELM_WRAP_MIXED);
   evas_object_smart_callback_add(entry, "changed,user", _endorse_task_newline, NULL);
   elm_entry_cnp_mode_set(entry, ELM_CNP_MODE_PLAINTEXT);
   markup = elm_entry_utf8_to_markup(text ? text : "");
   elm_entry_entry_set(entry, markup);
   free(markup);
   evas_object_size_hint_weight_set(entry, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(entry, EVAS_HINT_FILL, 0.5);
   endorse_theme_entry_extra_set(app, entry, done ? "strikethrough=on strikethrough_color=#8c8c8c " : NULL);
   if (done) evas_object_color_set(entry, 150, 150, 150, 150);
   evas_object_data_set(entry, "endorse.task.entry", entry);
   evas_object_show(entry);
   return entry;
}

static Evas_Object *
_endorse_task_add_entry(Endorse *app, Evas_Object *parent, Endorse_Task *task, const char *guide)
{
   Evas_Object *entry;

   entry = _endorse_task_entry(app, parent, "", EINA_FALSE);
   elm_object_part_text_set(entry, "guide", guide);
   evas_object_smart_callback_add(entry, "activated", _endorse_task_add_activated,
                                  _endorse_task_ref(entry, app, task, NULL));
   return entry;
}

static Evas_Object *
_endorse_task_delete_button(Endorse *app, Evas_Object *parent, Endorse_Task *task,
                            Endorse_Task *parent_task)
{
   Evas_Object *button, *icon;

   button = elm_button_add(parent);
   icon = elm_icon_add(button);
   if (elm_icon_standard_set(icon, "edit-delete") || elm_icon_standard_set(icon, "delete"))
      {
         elm_object_style_set(button, "endorse/icon");
         evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(15), ELM_SCALE_SIZE(15));
         evas_object_size_hint_min_set(button, ELM_SCALE_SIZE(29), ELM_SCALE_SIZE(27));
         elm_object_part_content_set(button, "icon", icon);
      }
   else
      {
         evas_object_del(icon);
         elm_object_text_set(button, "×");
      }
   elm_object_tooltip_text_set(button, _("Delete task"));
   elm_object_access_info_set(button, _("Delete task"));
   evas_object_size_hint_weight_set(button, 0, 0);
   evas_object_size_hint_align_set(button, 0.5, 0.5);
   evas_object_smart_callback_add(button, "clicked", _endorse_task_delete_clicked,
                                  _endorse_task_ref(button, app, task, parent_task));
   evas_object_show(button);
   return button;
}

/* TASKS-ACCORDION: subtasks and the "add subtask" field live in a collapsible section. */
static void _endorse_task_section_toggle(Endorse_Task_Ref *ref, Evas_Object *button);

static void
_endorse_task_expand_clicked(void *data, Evas_Object *button, void *event EINA_UNUSED)
{
   Endorse_Task_Ref *ref = data;

   if (!ref->task) return;
   /* TASKS-CARDS2: opened and closed in place (no rebuild), so nothing flickers. */
   _endorse_task_section_toggle(ref, button);
}

static Evas_Object *
_endorse_task_expand_button(Endorse *app, Evas_Object *parent, Endorse_Task *task)
{
   Evas_Object *button, *icon;
   const char *tip = task->expanded ? _("Hide subtasks") : _("Show subtasks");

   button = elm_button_add(parent);
   icon = elm_icon_add(button);
   if (elm_icon_standard_set(icon, task->expanded ? "go-down" : "go-next"))
      {
         elm_object_style_set(button, "endorse/icon");
         evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(15), ELM_SCALE_SIZE(15));
         evas_object_size_hint_min_set(button, ELM_SCALE_SIZE(29), ELM_SCALE_SIZE(27));
         elm_object_part_content_set(button, "icon", icon);
      }
   else
      {
         evas_object_del(icon);
         elm_object_text_set(button, task->expanded ? "▾" : "▸");
      }
   elm_object_tooltip_text_set(button, tip);
   elm_object_access_info_set(button, tip);
   evas_object_size_hint_weight_set(button, 0, 0);
   evas_object_size_hint_align_set(button, 0.5, 0.5);
   evas_object_smart_callback_add(button, "clicked", _endorse_task_expand_clicked,
                                  _endorse_task_ref(button, app, task, NULL));
   evas_object_show(button);
   return button;
}

static Evas_Object *
_endorse_task_row(Endorse *app, Evas_Object *parent, Endorse_Task *task, Endorse_Task *parent_task)
{
   Evas_Object *row, *check, *entry;

   row = elm_box_add(parent);
   elm_box_horizontal_set(row, EINA_TRUE);
   elm_box_padding_set(row, ELM_SCALE_SIZE(8), 0);
   evas_object_size_hint_weight_set(row, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(row, EVAS_HINT_FILL, 0.5);
   if (parent_task) evas_object_size_hint_padding_set(row, ELM_SCALE_SIZE(32), 0, 0, 0);

   check = endorse_theme_check_add(row);
   if (check)
      {
         elm_layout_signal_emit(check, task->done ? "endorse,check,init,on" : "endorse,check,init,off", "endorse");
         elm_layout_signal_callback_add(check, "endorse,check,clicked", "endorse",
                                        _endorse_task_check_clicked,
                                        _endorse_task_ref(check, app, task, parent_task));
      }
   else
      {
         check = elm_check_add(row);
         elm_check_state_set(check, task->done);
         evas_object_size_hint_align_set(check, 0.5, 0.5);
         evas_object_size_hint_weight_set(check, 0, 0);
         evas_object_smart_callback_add(check, "changed", _endorse_task_done_changed,
                                        _endorse_task_ref(check, app, task, parent_task));
      }
   elm_box_pack_end(row, check);
   evas_object_show(check);

   entry = _endorse_task_entry(app, row, task->text, task->done);
   evas_object_data_set(check, "endorse.task.entry.of", entry);
   evas_object_smart_callback_add(entry, "changed,user", _endorse_task_text_changed,
                                  _endorse_task_ref(entry, app, task, parent_task));
   elm_box_pack_end(row, entry);

   if (!parent_task) elm_box_pack_end(row, _endorse_task_expand_button(app, row, task));
   elm_box_pack_end(row, _endorse_task_delete_button(app, row, task, parent_task));
   evas_object_show(row);
   return row;
}

/* TASKS-ACCORDION: "Completed" section title: a label between two lines. */
static Evas_Object *
_endorse_tasks_section_header(Evas_Object *parent, const char *title)
{
   Evas_Object *box, *line, *label;
   int i;

   box = elm_box_add(parent);
   elm_box_horizontal_set(box, EINA_TRUE);
   elm_box_padding_set(box, ELM_SCALE_SIZE(8), 0);
   evas_object_size_hint_weight_set(box, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(box, EVAS_HINT_FILL, 0.5);

   label = elm_label_add(box);
   elm_object_text_set(label, eina_slstr_printf("<font_size=9>%s</font_size>", title));
   evas_object_size_hint_align_set(label, 0.5, 0.5);
   evas_object_size_hint_weight_set(label, 0, 0);
   for (i = 0; i < 2; i++)
      {
         line = elm_separator_add(box);
         elm_separator_horizontal_set(line, EINA_TRUE);
         evas_object_size_hint_weight_set(line, EVAS_HINT_EXPAND, 0);
         evas_object_size_hint_align_set(line, EVAS_HINT_FILL, 0.5);
         evas_object_show(line);
         if (i == 1) elm_box_pack_end(box, label);
         elm_box_pack_end(box, line);
      }
   evas_object_show(label);
   evas_object_show(box);
   return box;
}

/* TASKS-CARDS2: accordion animation (slide + fade) of the subtasks section, done in place.
 * The section sits in a scroller used only as a clip (style without edge shadows) next to a
 * spacer whose height is animated, so the cards below move smoothly. */
typedef struct
{
   Endorse *app;
   Endorse_Task *task;
   Evas_Object *card, *table, *spacer, *scroller, *inner, *entry;
   Ecore_Animator *animator;
   int dir; /* 1 opening, -1 closing */
} Endorse_Reveal;

static Evas_Object *
_endorse_task_section_fill(Endorse *app, Evas_Object *body, Endorse_Task *task)
{
   Eina_List *iterator;
   Endorse_Task *sub;
   Evas_Object *entry;

   EINA_LIST_FOREACH(task->subtasks, iterator, sub)
      elm_box_pack_end(body, _endorse_task_row(app, body, sub, task));
   entry = _endorse_task_add_entry(app, body, task, _("Add new subtask"));
   evas_object_size_hint_padding_set(entry, ELM_SCALE_SIZE(40), 0, 0, 0);
   elm_box_pack_end(body, entry);
   return entry;
}

static void
_endorse_reveal_del(void *data, Evas *evas EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse_Reveal *r = data;

   if (r->animator) ecore_animator_del(r->animator);
   if (r->spacer) evas_object_del(r->spacer);
   free(r);
}

static void
_endorse_reveal_set(Endorse_Reveal *r, double fraction)
{
   Evas_Coord h = 0;

   evas_object_size_hint_min_get(r->inner, NULL, &h);
   h = (Evas_Coord)(h * fraction);
   evas_object_size_hint_min_set(r->spacer, 0, h);
   evas_object_size_hint_max_set(r->spacer, -1, h);
   _endorse_fade_set(r->inner, (int)(255 * fraction));
}

static Eina_Bool
_endorse_reveal_tick(void *data, double pos)
{
   Endorse_Reveal *r = data;
   double eased = ecore_animator_pos_map(pos, ECORE_POS_MAP_SINUSOIDAL, 0, 0);

   if (pos < 1.0)
      {
         _endorse_reveal_set(r, r->dir > 0 ? eased : 1.0 - eased);
         return ECORE_CALLBACK_RENEW;
      }
   r->animator = NULL;
   if (r->dir > 0)
      {
         /* Open: from now on the section has its natural, live-resizing height. */
         evas_object_size_hint_min_set(r->spacer, 0, 0);
         evas_object_size_hint_max_set(r->spacer, -1, -1);
         elm_scroller_content_min_limit(r->scroller, EINA_FALSE, EINA_TRUE);
         _endorse_fade_set(r->inner, 255);
         if (r->entry) elm_object_focus_set(r->entry, EINA_TRUE);
      }
   else
      {
         elm_box_unpack(r->card, r->table);
         evas_object_del(r->table); /* frees r */
      }
   return ECORE_CALLBACK_CANCEL;
}

static Endorse_Reveal *
_endorse_reveal_add(Endorse *app, Evas_Object *card, Evas_Object *inner, Endorse_Task *task, int dir)
{
   Endorse_Reveal *r;

   r = calloc(1, sizeof(*r));
   if (!r) return NULL;
   r->app = app;
   r->task = task;
   r->card = card;
   r->inner = inner;
   r->dir = dir;

   r->table = elm_table_add(card);
   evas_object_size_hint_weight_set(r->table, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(r->table, EVAS_HINT_FILL, 0);
   evas_object_data_set(r->table, "endorse.reveal", r);
   evas_object_event_callback_add(r->table, EVAS_CALLBACK_DEL, _endorse_reveal_del, r);

   r->spacer = evas_object_rectangle_add(evas_object_evas_get(card));
   evas_object_color_set(r->spacer, 0, 0, 0, 0);
   evas_object_pass_events_set(r->spacer, EINA_TRUE);
   evas_object_size_hint_weight_set(r->spacer, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(r->spacer, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_size_hint_min_set(r->spacer, 0, 0);
   elm_table_pack(r->table, r->spacer, 0, 0, 1, 1);
   evas_object_show(r->spacer);

   r->scroller = elm_scroller_add(r->table);
   elm_object_style_set(r->scroller, "endorse/clip");
   elm_scroller_policy_set(r->scroller, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_OFF);
   elm_scroller_bounce_set(r->scroller, EINA_FALSE, EINA_FALSE);
   elm_scroller_wheel_disabled_set(r->scroller, EINA_TRUE);
   elm_scroller_movement_block_set(r->scroller, ELM_SCROLLER_MOVEMENT_BLOCK_HORIZONTAL |
                                                ELM_SCROLLER_MOVEMENT_BLOCK_VERTICAL);
   evas_object_size_hint_weight_set(r->scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(r->scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);
   evas_object_size_hint_weight_set(inner, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(inner, EVAS_HINT_FILL, 0);
   elm_object_content_set(r->scroller, inner);
   evas_object_show(inner);
   elm_table_pack(r->table, r->scroller, 0, 0, 1, 1);
   evas_object_show(r->scroller);
   evas_object_show(r->table);
   elm_box_pack_end(card, r->table);
   return r;
}

/* Called once the card has been laid out, so the natural height of the section is known. */
static void
_endorse_reveal_start(Endorse_Reveal *r)
{
   evas_smart_objects_calculate(evas_object_evas_get(r->card));
   _endorse_reveal_set(r, r->dir > 0 ? 0.0 : 1.0);
   r->animator = ecore_animator_timeline_add(0.28, _endorse_reveal_tick, r);
}

/* Open or close the subtasks of one task, in place. */
static void
_endorse_task_section_toggle(Endorse_Task_Ref *ref, Evas_Object *button)
{
   Endorse_Task *task = ref->task;
   Evas_Object *row, *card, *body, *kid, *icon;
   Endorse_Reveal *r = NULL;
   Eina_List *kids, *iterator;
   const char *tip;
   int index = 0, skip;

   row = elm_object_parent_widget_get(button);
   card = row ? elm_object_parent_widget_get(row) : NULL;
   if (!card)
      {
         task->expanded = !task->expanded;
         _endorse_tasks_rebuild_later(ref->app);
         return;
      }
   kids = elm_box_children_get(card);
   EINA_LIST_FOREACH(kids, iterator, kid)
      if (evas_object_data_get(kid, "endorse.reveal")) r = evas_object_data_get(kid, "endorse.reveal");
   if (r && r->animator)
      {
         eina_list_free(kids); /* still moving: ignore the click */
         return;
      }

   task->expanded = !task->expanded;
   icon = elm_object_part_content_get(button, "icon");
   if (icon) elm_icon_standard_set(icon, task->expanded ? "go-down" : "go-next");
   else elm_object_text_set(button, task->expanded ? "▾" : "▸");
   tip = task->expanded ? _("Hide subtasks") : _("Show subtasks");
   elm_object_tooltip_text_set(button, tip);
   elm_object_access_info_set(button, tip);

   if (task->expanded)
      {
         if (!r)
            {
               body = elm_box_add(card);
               elm_box_padding_set(body, 0, ELM_SCALE_SIZE(2));
               r = _endorse_reveal_add(ref->app, card, body, task, 1);
               if (r) r->entry = _endorse_task_section_fill(ref->app, body, task);
            }
      }
   else if (!r)
      {
         /* Move the section (everything after the task row and its summary) into a reveal. */
         skip = 1 + (task->subtasks ? 1 : 0);
         body = elm_box_add(card);
         elm_box_padding_set(body, 0, ELM_SCALE_SIZE(2));
         EINA_LIST_FOREACH(kids, iterator, kid)
            {
               if (index++ < skip) continue;
               elm_box_unpack(card, kid);
               elm_box_pack_end(body, kid);
            }
         r = _endorse_reveal_add(ref->app, card, body, task, -1);
      }
   else
      {
         r->dir = -1;
         elm_scroller_content_min_limit(r->scroller, EINA_FALSE, EINA_FALSE);
      }
   eina_list_free(kids);
   if (r)
      {
         r->dir = task->expanded ? 1 : -1;
         _endorse_reveal_start(r);
      }
   else _endorse_tasks_rebuild_later(ref->app);
}

static void
_endorse_tasks_progress_update(Endorse *app)
{
   Evas_Object *label;
   char *text;

   label = evas_object_data_get(app->tasks_view, "endorse.tasks.progress");
   if (!label || !app->selected) return;
   text = _endorse_tasks_summary(app->selected->tasks);
   elm_object_text_set(label, text);
   free(text);
}

static void
_endorse_tasks_rebuild(Endorse *app)
{
   Evas_Object *list, *card, *entry, *label, *separator, *focus_entry = NULL;
   Endorse_Task *task, *sub, *focus_task;
   Endorse_Note *note, *last;
   Eina_List *iterator, *sub_iterator;
   Evas_Object *scroller;
   Evas_Coord rx = 0, ry = 0, rw = 0, rh = 0;
   int pass;
   Eina_Bool completed_header = EINA_FALSE, cards;
   Evas_Object *shell;

   if (!app->tasks_view) return;
   cards = app->config->theme == ENDORSE_THEME_CLARITY;
   list = evas_object_data_get(app->tasks_view, "endorse.tasks.list");
   focus_task = evas_object_data_get(app->tasks_view, "endorse.tasks.focus");
   evas_object_data_del(app->tasks_view, "endorse.tasks.focus");
   note = app->selected;

   /* Keep the scroll position when the same list is rebuilt (check, config events...). */
   scroller = evas_object_data_get(app->tasks_view, "endorse.tasks.scroller");
   last = evas_object_data_get(app->tasks_view, "endorse.tasks.note");
   evas_object_data_set(app->tasks_view, "endorse.tasks.note", note);
   if (scroller && last == note) elm_scroller_region_get(scroller, &rx, &ry, &rw, &rh);
   else scroller = NULL;

   elm_box_clear(list);
   if (!note || note->kind != ENDORSE_NOTE_TASKS) return;
   _endorse_tasks_progress_update(app);

   /* Pending tasks first, completed ones at the end. */
   for (pass = 0; pass < 2; pass++)
   EINA_LIST_FOREACH(note->tasks, iterator, task)
      {
         if ((task->done ? 1 : 0) != pass) continue;
         if (pass == 1 && !completed_header)
            {
               completed_header = EINA_TRUE;
               elm_box_pack_end(list, _endorse_tasks_section_header(list, _("Completed")));
            }
         card = elm_box_add(list);
         elm_box_padding_set(card, 0, ELM_SCALE_SIZE(2));
         evas_object_size_hint_weight_set(card, EVAS_HINT_EXPAND, 0);
         evas_object_size_hint_align_set(card, EVAS_HINT_FILL, 0);
         elm_box_pack_end(card, _endorse_task_row(app, card, task, NULL));

         if (task->subtasks)
            {
               char *summary = _endorse_tasks_summary(task->subtasks);

               label = elm_label_add(card);
               elm_object_text_set(label, eina_slstr_printf("<font_size=9>%s</font_size>", summary));
               free(summary);
               evas_object_size_hint_align_set(label, 0, 0.5);
               evas_object_size_hint_padding_set(label, ELM_SCALE_SIZE(40), 0, 0, 0);
               elm_box_pack_end(card, label);
               evas_object_show(label);
            }
         if (task->expanded)
            {
               entry = _endorse_task_section_fill(app, card, task);
               if (task == focus_task) focus_entry = entry;
            }

         evas_object_show(card);
         shell = cards ? endorse_theme_task_card_add(list) : NULL;
         if (shell)
            {
               /* Clarity: a subtle card per task instead of separator lines. */
               elm_object_part_content_set(shell, "endorse.task.content", card);
               elm_box_pack_end(list, shell);
               continue;
            }
         elm_box_pack_end(list, card);

         separator = elm_separator_add(list);
         elm_separator_horizontal_set(separator, EINA_TRUE);
         evas_object_size_hint_weight_set(separator, EVAS_HINT_EXPAND, 0);
         evas_object_size_hint_align_set(separator, EVAS_HINT_FILL, 0.5);
         elm_box_pack_end(list, separator);
         evas_object_show(separator);
      }
   /* TASKS-CARDS2: sections open and close in place (see _endorse_task_section_toggle). */
   if (scroller)
      {
         evas_smart_objects_calculate(evas_object_evas_get(list));
         elm_scroller_region_show(scroller, rx, ry, rw, rh);
      }
   /* No fade-in of the whole list: it made it blink. */
   evas_object_data_del(app->tasks_view, "endorse.tasks.fade");
   if (focus_entry) elm_object_focus_set(focus_entry, EINA_TRUE);
}

static Evas_Object *
_endorse_tasks_view_add(Endorse *app)
{
   Evas_Object *view, *entry, *progress, *scroller, *list;

   view = elm_box_add(app->editor);
   elm_box_padding_set(view, 0, ELM_SCALE_SIZE(8));
   evas_object_size_hint_weight_set(view, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(view, EVAS_HINT_FILL, EVAS_HINT_FILL);

   entry = _endorse_task_add_entry(app, view, NULL, _("Add new task"));
   elm_box_pack_end(view, entry);

   progress = elm_label_add(view);
   evas_object_size_hint_align_set(progress, 0, 0.5);
   evas_object_size_hint_padding_set(progress, ELM_SCALE_SIZE(6), 0, 0, 0);
   elm_box_pack_end(view, progress);
   evas_object_show(progress);

   scroller = elm_scroller_add(view);
   elm_scroller_policy_set(scroller, ELM_SCROLLER_POLICY_OFF, ELM_SCROLLER_POLICY_AUTO);
   elm_scroller_bounce_set(scroller, EINA_FALSE, EINA_FALSE);
   evas_object_size_hint_weight_set(scroller, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_align_set(scroller, EVAS_HINT_FILL, EVAS_HINT_FILL);
   list = elm_box_add(scroller);
   elm_box_padding_set(list, 0, ELM_SCALE_SIZE(6));
   evas_object_size_hint_weight_set(list, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(list, EVAS_HINT_FILL, 0);
   elm_object_content_set(scroller, list);
   evas_object_show(list);
   elm_box_pack_end(view, scroller);
   evas_object_show(scroller);

   evas_object_data_set(view, "endorse.tasks.list", list);
   evas_object_data_set(view, "endorse.tasks.scroller", scroller);
   evas_object_data_set(view, "endorse.tasks.progress", progress);
   evas_object_data_set(view, "endorse.tasks.add", entry);
   evas_object_hide(view);
   return view;
}

/* Swap the free-text editor for the task view (and back) depending on the note. */
static void
_endorse_editor_mode(Endorse *app, Eina_Bool tasks)
{
   if (!app->tasks_view || tasks == app->tasks_mode) return;
   app->tasks_mode = tasks;
   if (tasks)
      {
         elm_box_unpack(app->editor, app->description);
         evas_object_hide(app->description);
         elm_box_pack_end(app->editor, app->tasks_view);
         evas_object_show(app->tasks_view);
      }
   else
      {
         elm_box_unpack(app->editor, app->tasks_view);
         evas_object_hide(app->tasks_view);
         elm_box_pack_end(app->editor, app->description);
         evas_object_show(app->description);
      }
}

void
endorse_tasks_refresh(Endorse *app)
{
   Evas_Object *focused;

   if (!app->tasks_view || !app->tasks_mode) return;
   /* Palette/config events must not recreate the rows while the user is typing in one. */
   focused = elm_object_focused_object_get(app->win);
   if (focused && evas_object_data_get(focused, "endorse.task.entry"))
      {
         if (getenv("ENDORSE_DEBUG")) fprintf(stderr, "[endorse] rebuild of tasks skipped (typing)\n");
         return;
      }
   if (getenv("ENDORSE_DEBUG")) fprintf(stderr, "[endorse] tasks refresh\n");
   _endorse_tasks_rebuild(app);
}

static void
_endorse_editor_set(Endorse *app, Endorse_Note *note, Elm_Object_Item *item)
{
   char *title;
   char *description;

   title = elm_entry_utf8_to_markup(note && note->title ? note->title : "");
   description = elm_entry_utf8_to_markup(note && note->description ? note->description : "");

   app->loading = EINA_TRUE;
   app->selected = note;
   app->selected_item = item;

   elm_entry_entry_set(app->title, title);
   elm_entry_entry_set(app->description, description);
   elm_object_part_text_set(app->title, "guide", note ? _("Title") : "");
   elm_object_part_text_set(app->description, "guide",
                            note ? _("Write a note…") : _("Create a note to begin."));
   elm_object_disabled_set(app->title, !note);
   elm_object_disabled_set(app->description, !note);
   _endorse_favourite_update(app);
   _endorse_editor_mode(app, note && note->kind == ENDORSE_NOTE_TASKS);
   _endorse_tasks_rebuild(app);
   app->loading = EINA_FALSE;

   free(title);
   free(description);
}

static void
_endorse_editor_changed(void *data, Evas_Object *object, void *event EINA_UNUSED)
{
   Endorse *app;
   char **field, *value;
   Elm_Object_Item *previous;

   app = data;

   if (app->loading || !app->selected) return;

   field = object == app->title ? &app->selected->title : &app->selected->description;
   value = elm_entry_markup_to_utf8(elm_entry_entry_get(object));
   if (!value) return;

   free(*field);
   *field = value;
   previous = elm_genlist_item_prev_get(app->selected_item);
   if ((previous && elm_genlist_item_type_get(previous) != ELM_GENLIST_ITEM_GROUP) ||
       (!app->selected->favourite && _endorse_note_group(app->selected, app->list_day) !=
                                    ENDORSE_GROUP_TODAY))
      app->list_needs_sort = EINA_TRUE;

   app->selected->modified = time(NULL);
   app->selected->dirty = EINA_TRUE;
   app->dirty = EINA_TRUE;
   elm_genlist_item_fields_update(app->selected_item, NULL, ELM_GENLIST_ITEM_FIELD_TEXT);

   if (app->save_timer) ecore_timer_del(app->save_timer);
   app->save_timer = ecore_timer_add(0.5, _endorse_autosave, app);
   if (!app->save_timer) _endorse_autosave(app);
}

void
endorse_ui_note_touched(Endorse *app)
{
   Elm_Object_Item *previous;

   if (app->loading || !app->selected) return;

   previous = elm_genlist_item_prev_get(app->selected_item);
   if ((previous && elm_genlist_item_type_get(previous) != ELM_GENLIST_ITEM_GROUP) ||
       (!app->selected->favourite && _endorse_note_group(app->selected, app->list_day) !=
                                    ENDORSE_GROUP_TODAY))
      app->list_needs_sort = EINA_TRUE;

   app->selected->modified = time(NULL);
   app->selected->dirty = EINA_TRUE;
   app->dirty = EINA_TRUE;
   elm_genlist_item_fields_update(app->selected_item, NULL, ELM_GENLIST_ITEM_FIELD_TEXT);
   _endorse_tasks_progress_update(app);

   if (app->save_timer) ecore_timer_del(app->save_timer);
   app->save_timer = ecore_timer_add(0.5, _endorse_autosave, app);
   if (!app->save_timer) _endorse_autosave(app);
}

static char *
_endorse_row_text(void *data, Evas_Object *list, const char *part)
{
   Endorse *app;
   Endorse_Note *note;

   app = evas_object_data_get(list, "endorse.app");
   note = data;

   if (!strcmp(part, "elm.text"))
      return elm_entry_utf8_to_markup(_endorse_note_title(note));
   if (strcmp(part, "elm.text.sub")) return NULL;

   if (note->kind == ENDORSE_NOTE_TASKS)
      {
         char *date = _endorse_note_relative_date(note, app->list_day);
         char *progress = _endorse_tasks_summary(note->tasks);
         char text[256];

         snprintf(text, sizeof(text), "%s · %s", progress ? progress : "", date ? date : "");
         free(date);
         free(progress);
         return strdup(text);
      }

   return _endorse_note_relative_date(note, app->list_day);
}

static char *
_endorse_group_text(void *data, Evas_Object *list EINA_UNUSED, const char *part)
{
   if (strcmp(part, "elm.text")) return NULL;
   return elm_entry_utf8_to_markup(_((const char *)data));
}

static void
_endorse_popup_dismiss(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   evas_object_del(app->popup);
   app->popup = NULL;
}

static void
_endorse_delete_confirm(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;
   Endorse_Note *note, *target;

   app = data;
   note = evas_object_data_get(app->popup, "endorse.note");

   _endorse_popup_dismiss(app, NULL, NULL);
   if (!endorse_note_delete(note))
      {
         _endorse_status_set(app, _("Could not delete the note."));
         return;
      }

   app->config->notes = eina_list_remove(app->config->notes, note);
   _endorse_status_set(app, "");

   target = app->selected == note ? NULL : app->selected;
   _endorse_list_rebuild(app, target);
   endorse_note_free(note);
}

static void
_endorse_delete_clicked(void *data, Evas_Object *object, void *event EINA_UNUSED)
{
   Endorse *app;
   Endorse_Note *note;
   Evas_Object *cancel, *confirm;

   app = data;
   note = evas_object_data_get(object, "endorse.note");

   if (app->popup) return;

   app->popup = elm_popup_add(app->win);
   evas_object_data_set(app->popup, "endorse.note", note);
   elm_object_part_text_set(app->popup, "title,text", _("Delete note?"));
   elm_object_text_set(app->popup, _("The note will be permanently deleted."));

   cancel = elm_button_add(app->popup);
   elm_object_style_set(cancel, "endorse/paper");
   elm_object_text_set(cancel, _("Cancel"));
   elm_object_part_content_set(app->popup, "button1", cancel);
   evas_object_smart_callback_add(cancel, "clicked", _endorse_popup_dismiss, app);

   confirm = elm_button_add(app->popup);
   elm_object_style_set(confirm, "endorse/action");
   elm_object_text_set(confirm, _("Delete"));
   elm_object_part_content_set(app->popup, "button2", confirm);
   evas_object_smart_callback_add(confirm, "clicked", _endorse_delete_confirm, app);

   evas_object_smart_callback_add(app->popup, "block,clicked", _endorse_popup_dismiss, app);
   evas_object_show(app->popup);
}

static void
_endorse_favourite_clicked(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;
   Endorse_Note *note;
   int previous;

   app = data;
   note = app->selected;
   if (!note) return;

   previous = note->favourite;
   note->favourite = !previous;

   if (!endorse_note_save(note))
      {
         note->favourite = previous;
         _endorse_status_set(app, _("Could not update Favourites."));
         return;
      }

   _endorse_status_set(app, "");
   _endorse_favourite_update(app);
   _endorse_list_rebuild(app, note);
}

static Evas_Object *
_endorse_row_content(void *data, Evas_Object *list, const char *part)
{
   Endorse *app;
   Evas_Object *button, *icon;

   if (strcmp(part, "elm.swallow.end")) return NULL;

   app = evas_object_data_get(list, "endorse.app");
   button = elm_button_add(list);
   icon = elm_icon_add(button);
   if (elm_icon_standard_set(icon, "edit-delete") || elm_icon_standard_set(icon, "delete"))
      {
         elm_object_style_set(button, "endorse/icon");
         evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(15), ELM_SCALE_SIZE(15));
         evas_object_size_hint_min_set(button, ELM_SCALE_SIZE(29), ELM_SCALE_SIZE(27));
         elm_object_part_content_set(button, "icon", icon);
      }
   else
      {
         evas_object_del(icon);
         elm_object_style_set(button, "endorse/paper");
         elm_object_text_set(button, _("Delete"));
      }

   elm_object_tooltip_text_set(button, _("Delete note"));
   elm_object_access_info_set(button, _("Delete note"));
   /* Genlist may realize this content before item append returns. */
   evas_object_data_set(button, "endorse.note", data);
   evas_object_smart_callback_add(button, "clicked", _endorse_delete_clicked, app);
   return button;
}

static void
_endorse_row_selected(void *data, Evas_Object *object EINA_UNUSED, void *event)
{
   Endorse *app;
   Elm_Object_Item *item;

   app = data;
   item = event;

   if (app->rebuilding || elm_genlist_item_type_get(item) == ELM_GENLIST_ITEM_GROUP) return;

   _endorse_editor_set(app, elm_object_item_data_get(item), item);
   endorse_theme_animate(app->frame);
}

static int
_endorse_note_order(const void *a, const void *b)
{
   const Endorse_Note *first, *second;

   first = a;
   second = b;

   if (!!first->favourite != !!second->favourite)
      return first->favourite ? -1 : 1;
   if (first->modified != second->modified)
      return first->modified > second->modified ? -1 : 1;

   return (first->id < second->id) - (first->id > second->id);
}

static void
_endorse_list_rebuild(Endorse *app, Endorse_Note *target)
{
   Eina_List *sorted, *iterator;
   Endorse_Note *note;
   Endorse_Note_Group group, previous;
   Elm_Object_Item *header, *item, *selected, *first;

   app->list_day = _endorse_today();
   app->list_needs_sort = EINA_FALSE;
   app->rebuilding = EINA_TRUE;
   sorted = eina_list_sort(eina_list_clone(app->config->notes), 0, _endorse_note_order);
   previous = ENDORSE_GROUP_COUNT;
   header = NULL;
   selected = NULL;
   first = NULL;

   elm_genlist_clear(app->list);
   EINA_LIST_FOREACH(sorted, iterator, note)
      {
         group = _endorse_note_group(note, app->list_day);
         if (group != previous)
            {
               header = elm_genlist_item_append(app->list, app->group_class,
                                                _endorse_group_names[group], NULL,
                                                ELM_GENLIST_ITEM_GROUP, NULL, NULL);
               if (header) elm_genlist_item_select_mode_set(header, ELM_OBJECT_SELECT_MODE_NONE);
               previous = group;
            }

         item = elm_genlist_item_append(app->list, app->row_class, note, header,
                                        ELM_GENLIST_ITEM_NONE, NULL, NULL);
         if (!first) first = item;
         if (note == target) selected = item;
      }
   eina_list_free(sorted);

   if (!selected) selected = first;
   if (selected) elm_genlist_item_selected_set(selected, EINA_TRUE);

   note = selected ? elm_object_item_data_get(selected) : NULL;
   if (note != app->selected || !note)
      _endorse_editor_set(app, note, selected);
   else app->selected_item = selected;

   if (selected) elm_genlist_item_show(selected, ELM_GENLIST_ITEM_SCROLLTO_IN);
   app->rebuilding = EINA_FALSE;
}

static Eina_Bool
_endorse_date_tick(void *data)
{
   Endorse *app;

   app = data;

   if (_endorse_today() != app->list_day)
      _endorse_list_rebuild(app, app->selected);

   return ECORE_CALLBACK_RENEW;
}

static void
_endorse_note_new(Endorse *app, int kind)
{
   Endorse_Note *note;

   note = calloc(1, sizeof(Endorse_Note));

   if (!note) return;
   note->kind = kind;
   note->modified = time(NULL);
   if (!endorse_note_save(note))
      {
         _endorse_status_set(app, _("Could not create the note."));
         endorse_note_free(note);
         return;
      }

   app->config->notes = eina_list_prepend(app->config->notes, note);
   _endorse_status_set(app, "");

   _endorse_list_rebuild(app, note);
   endorse_theme_animate(app->frame);
   elm_object_focus_set(app->title, EINA_TRUE);
}

static void
_endorse_add_clicked(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   _endorse_note_new(data, ENDORSE_NOTE_TEXT);
}

static void
_endorse_add_tasks_clicked(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   _endorse_note_new(data, ENDORSE_NOTE_TASKS);
}

static void
_endorse_close(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   if (app->dirty && !_endorse_save(app)) return;
   elm_exit();
}

static void
_endorse_shuffle_clicked(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   if (!app->config->notes)
      _endorse_status_set(app, _("Create a note before shuffling."));
   else if (!endorse_shuffle_show(app))
      _endorse_status_set(app, _("Could not open the random note."));
   else if (!app->dirty)
      _endorse_status_set(app, "");
}

static void
_endorse_menu_about(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   endorse_about_show(data);
}

static void
_endorse_settings_close(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   evas_object_del(data);
}

static void
_endorse_settings_apply(void *data, Evas_Object *button, void *event EINA_UNUSED)
{
   Endorse *app = data;
   Evas_Object *radio = evas_object_data_get(button, "theme");
   Endorse_Theme theme = elm_radio_value_get(radio);
   Evas_Object *popup = evas_object_data_get(button, "settings");

   if (!endorse_theme_set(app, theme))
     _endorse_status_set(app, _("Could not load the theme."));
   else if (!endorse_config_save(app->config))
     _endorse_status_set(app, _("Could not save preferences."));
   evas_object_del(popup);
}

static void
_endorse_settings_show(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   static const Endorse_Theme themes[] = {
      ENDORSE_THEME_DEFAULT, ENDORSE_THEME_CLARITY, ENDORSE_THEME_BLUE_HOUR, ENDORSE_THEME_MIDNIGHT,
      ENDORSE_THEME_PARCHMENT, ENDORSE_THEME_VOLTAGE, ENDORSE_THEME_POST_IT
   };
   Endorse *app = data;
   Evas_Object *popup = elm_popup_add(app->win);
   Evas_Object *box = elm_box_add(popup);
   Evas_Object *heading = elm_label_add(box);
   Evas_Object *table = elm_table_add(box);
   Evas_Object *group = NULL;
   Evas_Object *cancel = elm_button_add(popup);
   Evas_Object *apply = elm_button_add(popup);

   elm_object_part_text_set(popup, "title,text", _("Settings"));
   elm_object_text_set(heading, _("Theme"));
   elm_box_padding_set(box, 0, ELM_SCALE_SIZE(8));
   elm_object_content_set(popup, box);
   elm_box_pack_end(box, heading);
   evas_object_size_hint_align_set(heading, 0, 0.5);
   evas_object_show(heading);
   elm_table_homogeneous_set(table, EINA_TRUE);
   elm_table_padding_set(table, ELM_SCALE_SIZE(10), ELM_SCALE_SIZE(3));
   elm_box_pack_end(box, table);
   evas_object_show(table);
   for (size_t i = 0; i < EINA_C_ARRAY_LENGTH(themes); i++)
     {
        Evas_Object *radio = elm_radio_add(table);
        elm_object_text_set(radio, endorse_theme_name_get(themes[i]));
        elm_radio_state_value_set(radio, themes[i]);
        elm_object_part_content_set(radio, "icon", endorse_theme_swatch_add(radio, themes[i]));
        if (group) elm_radio_group_add(radio, group);
        else group = radio;
        evas_object_size_hint_align_set(radio, 0, 0.5);
        evas_object_size_hint_weight_set(radio, EVAS_HINT_EXPAND, 0);
        elm_table_pack(table, radio, i % 2, i / 2, 1, 1);
        evas_object_show(radio);
     }
   elm_radio_value_set(group, app->config->theme);
   elm_object_text_set(cancel, _("Cancel"));
   elm_object_text_set(apply, _("Apply"));
   evas_object_data_set(apply, "theme", group);
   evas_object_data_set(apply, "settings", popup);
   evas_object_smart_callback_add(cancel, "clicked", _endorse_settings_close, popup);
   evas_object_smart_callback_add(apply, "clicked", _endorse_settings_apply, app);
   evas_object_smart_callback_add(popup, "block,clicked", _endorse_settings_close, popup);
   elm_object_part_content_set(popup, "button1", cancel);
   elm_object_part_content_set(popup, "button2", apply);
   evas_object_show(box);
   evas_object_show(popup);
}

static void
_endorse_menu_clicked(void *data, Evas_Object *button, void *event EINA_UNUSED)
{
   Endorse *app;
   Evas_Coord x, y, height;

   app = data;

   if (!app->menu)
      {
         app->menu = elm_menu_add(app->win);
         elm_menu_item_add(app->menu, NULL, "document-new", _("New note"), _endorse_add_clicked, app);
         elm_menu_item_add(app->menu, NULL, "view-list-details", _("New task list"),
                           _endorse_add_tasks_clicked, app);
         elm_menu_item_add(app->menu, NULL, "preferences-system", _("Settings"),
                           _endorse_settings_show, app);
         elm_menu_item_separator_add(app->menu, NULL);
         elm_menu_item_add(app->menu, NULL, "help-about", _("About Endorse"), _endorse_menu_about, app);
         elm_menu_item_add(app->menu, NULL, "application-exit", _("Quit"), _endorse_close, app);
      }

   evas_object_geometry_get(button, &x, &y, NULL, &height);
   elm_menu_move(app->menu, x, y + height);
   elm_menu_open(app->menu);
}

static void
_endorse_minimize(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   elm_win_iconified_set(app->win, EINA_TRUE);
}

static void
_endorse_maximize(void *data, Evas_Object *object EINA_UNUSED, void *event EINA_UNUSED)
{
   Endorse *app;

   app = data;

   elm_win_maximized_set(app->win, !elm_win_maximized_get(app->win));
}

static void
_endorse_maximized_changed(void *data, Evas_Object *object, void *event EINA_UNUSED)
{
   Endorse *app;
   Eina_Bool maximized;
   Evas_Object *icon;
   const char *label;

   app = data;
   maximized = elm_win_maximized_get(object);
   icon = elm_object_part_content_get(app->maximize, "icon");
   label = maximized ? _("Restore window") : _("Maximize window");

   if (!icon || !endorse_theme_icon_set(icon, maximized ? "restore" : "maximize"))
      elm_object_text_set(app->maximize, label);

   elm_object_tooltip_text_set(app->maximize, label);
   elm_object_access_info_set(app->maximize, label);

   endorse_theme_window_state_set(app->win, app->frame,
                                  !endorse_theme_native(app->config->theme));
}

static void
_endorse_drag(void *data, Evas *evas EINA_UNUSED, Evas_Object *object EINA_UNUSED, void *event)
{
   Endorse *app;
   Evas_Event_Mouse_Down *mouse;

   app = data;
   mouse = event;

   if (mouse->button != 1 || !elm_win_borderless_get(app->win)) return;
   if (mouse->flags & EVAS_BUTTON_DOUBLE_CLICK)
      _endorse_maximize(app, NULL, NULL);
   else elm_win_move_resize_start(app->win, ELM_WIN_MOVE_RESIZE_MOVE);
}

static void
_endorse_resize(void *data, Evas *evas EINA_UNUSED, Evas_Object *object EINA_UNUSED, void *event)
{
   Endorse *app;
   Evas_Event_Mouse_Down *mouse;

   app = data;
   mouse = event;

   if (mouse->button == 1 && !elm_win_maximized_get(app->win) && !elm_win_fullscreen_get(app->win))
      elm_win_move_resize_start(app->win, ELM_WIN_MOVE_RESIZE_BOTTOM | ELM_WIN_MOVE_RESIZE_RIGHT);
}

static void
_endorse_pack(Evas_Object *box, Evas_Object *child, double horizontal, double vertical)
{
   evas_object_size_hint_weight_set(child, horizontal, vertical);
   evas_object_size_hint_align_set(child, EVAS_HINT_FILL, EVAS_HINT_FILL);
   elm_box_pack_end(box, child);
   evas_object_show(child);
}

static Evas_Object *
_endorse_title_button(Evas_Object *box, const char *name, const char *label,
                      Evas_Smart_Cb callback, Endorse *app)
{
   Evas_Object *button;
   Evas_Object *icon;

   button = elm_button_add(box);
   icon = elm_layout_add(button);

   if (endorse_theme_icon_set(icon, name))
      {
         elm_object_style_set(button, "endorse/chrome");
         evas_object_size_hint_min_set(icon, ELM_SCALE_SIZE(16), ELM_SCALE_SIZE(16));
         elm_object_part_content_set(button, "icon", icon);
      }
   else
      {
         evas_object_del(icon);
         elm_object_style_set(button, "endorse/paper");
         elm_object_text_set(button, label);
      }

   evas_object_size_hint_min_set(button, ELM_SCALE_SIZE(34), ELM_SCALE_SIZE(32));
   elm_object_tooltip_text_set(button, label);
   elm_object_access_info_set(button, label);
   evas_object_smart_callback_add(button, "clicked", callback, app);
   _endorse_pack(box, button, 0, 0);

   return button;
}

static Evas_Object *
_endorse_entry(Endorse *app, Evas_Object *box, Eina_Bool single_line)
{
   Evas_Object *entry;

   entry = elm_entry_add(box);

   elm_entry_single_line_set(entry, single_line);
   elm_entry_scrollable_set(entry, EINA_TRUE);
   elm_entry_cnp_mode_set(entry, ELM_CNP_MODE_PLAINTEXT);
   evas_object_smart_callback_add(entry, "changed,user", _endorse_editor_changed, app);
   _endorse_pack(box, entry, EVAS_HINT_EXPAND, single_line ? 0 : EVAS_HINT_EXPAND);

   return entry;
}

Eina_Bool
endorse_ui_add(Endorse *app)
{
   Evas_Object *root, *bar, *spacer, *drag_area, *panes, *sidebar, *title_row, *footer, *icon;

   app->win = elm_win_add(NULL, "endorse", ELM_WIN_BASIC);
   if (!app->win) return EINA_FALSE;
   elm_win_title_set(app->win, "Endorse");
   evas_object_smart_callback_add(app->win, "delete,request", _endorse_close, app);

   icon = elm_icon_add(app->win);
   if (elm_icon_standard_set(icon, "endorse") ||
       elm_image_file_set(icon, ENDORSE_ICON_FILE, NULL))
      elm_win_icon_object_set(app->win, icon);
   else evas_object_del(icon);

   app->frame = elm_layout_add(app->win);
   if (!endorse_theme_set(app, app->config->theme))
      {
         fprintf(stderr, "%s\n", _("Could not load the Endorse theme. Set ENDORSE_THEME_FILE or install Endorse."));
         evas_object_del(app->win);
         return EINA_FALSE;
      }
   evas_object_size_hint_weight_set(app->frame, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_size_hint_min_set(app->frame, ELM_SCALE_SIZE(520), ELM_SCALE_SIZE(340));
   elm_win_resize_object_add(app->win, app->frame);
   endorse_theme_window_bind(app->win, app->frame,
                             !endorse_theme_native(app->config->theme));
   evas_object_show(app->frame);

   root = elm_box_add(app->frame);
   elm_box_padding_set(root, 0, ELM_SCALE_SIZE(12));
   elm_object_part_content_set(app->frame, "endorse.content", root);
   evas_object_show(root);

   bar = app->header_bar = elm_box_add(app->frame);
   elm_box_horizontal_set(bar, EINA_TRUE);
   elm_box_padding_set(bar, ELM_SCALE_SIZE(8), 0);
   if (edje_object_part_exists(elm_layout_edje_get(app->frame), "endorse.header"))
      {
         elm_object_part_content_set(app->frame, "endorse.header", bar);
         evas_object_show(bar);
      }
   else _endorse_pack(root, bar, EVAS_HINT_EXPAND, 0);

   _endorse_title_button(bar, "menu", _("Menu"), _endorse_menu_clicked, app);
   _endorse_title_button(bar, "add", _("New note"), _endorse_add_clicked, app);
   _endorse_title_button(bar, "tasks", _("New task list"), _endorse_add_tasks_clicked, app);
   _endorse_title_button(bar, "shuffle", _("Random note"), _endorse_shuffle_clicked, app);

   drag_area = evas_object_rectangle_add(evas_object_evas_get(bar));
   evas_object_color_set(drag_area, 0, 0, 0, 0);
   evas_object_event_callback_add(drag_area, EVAS_CALLBACK_MOUSE_DOWN, _endorse_drag, app);
   if (elm_layout_content_set(app->frame, "endorse.header.events", drag_area))
      {
         evas_object_pass_events_set(drag_area, endorse_theme_native(app->config->theme));
         evas_object_show(drag_area);
         spacer = evas_object_rectangle_add(evas_object_evas_get(bar));
         evas_object_color_set(spacer, 0, 0, 0, 0);
         evas_object_pass_events_set(spacer, EINA_TRUE);
         _endorse_pack(bar, spacer, EVAS_HINT_EXPAND, 0);
      }
   else _endorse_pack(bar, drag_area, EVAS_HINT_EXPAND, 0);

   app->window_buttons = elm_box_add(bar);
   elm_box_horizontal_set(app->window_buttons, EINA_TRUE);
   elm_box_padding_set(app->window_buttons, ELM_SCALE_SIZE(8), 0);
   _endorse_title_button(app->window_buttons, "minimize", _("Minimize window"),
                         _endorse_minimize, app);
   app->maximize = _endorse_title_button(app->window_buttons, "maximize", _("Maximize window"),
                                         _endorse_maximize, app);
   _endorse_title_button(app->window_buttons, "close", _("Close window"), _endorse_close, app);
   evas_object_size_hint_align_set(app->window_buttons, EVAS_HINT_FILL, EVAS_HINT_FILL);
   if (!endorse_theme_native(app->config->theme))
      {
         elm_box_pack_end(bar, app->window_buttons);
         evas_object_show(app->window_buttons);
      }
   evas_object_smart_callback_add(app->win, "maximized", _endorse_maximized_changed, app);
   evas_object_smart_callback_add(app->win, "unmaximized", _endorse_maximized_changed, app);
   evas_object_smart_callback_add(app->win, "fullscreen", _endorse_maximized_changed, app);
   evas_object_smart_callback_add(app->win, "unfullscreen", _endorse_maximized_changed, app);

   panes = elm_panes_add(root);
   _endorse_pack(root, panes, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   app->card_list = endorse_theme_card_add(panes);
   sidebar = elm_box_add(app->card_list ? app->card_list : panes);
   elm_box_padding_set(sidebar, 0, ELM_SCALE_SIZE(8));
   if (app->card_list)
      {
         elm_object_part_content_set(app->card_list, "endorse.card.content", sidebar);
         elm_object_part_content_set(panes, "left", app->card_list);
      }
   else elm_object_part_content_set(panes, "left", sidebar);
   evas_object_show(sidebar);

   app->sidebar_label = elm_label_add(sidebar);
   endorse_theme_label_set(app, app->sidebar_label, _("Notes"), 15);
   _endorse_pack(sidebar, app->sidebar_label, EVAS_HINT_EXPAND, 0);
   evas_object_size_hint_align_set(app->sidebar_label, 0, 0.5);
   evas_object_size_hint_padding_set(app->sidebar_label, ELM_SCALE_SIZE(8), 0, 0, 0);

   app->list = elm_genlist_add(sidebar);
   evas_object_data_set(app->list, "endorse.app", app);
   elm_genlist_mode_set(app->list, ELM_LIST_COMPRESS);
   _endorse_pack(sidebar, app->list, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   evas_object_smart_callback_add(app->list, "selected", _endorse_row_selected, app);

   app->card_editor = endorse_theme_card_add(panes);
   app->editor = elm_box_add(app->card_editor ? app->card_editor : panes);
   elm_box_padding_set(app->editor, 0, ELM_SCALE_SIZE(8));
   if (app->card_editor)
      {
         elm_object_part_content_set(app->card_editor, "endorse.card.content", app->editor);
         elm_object_part_content_set(panes, "right", app->card_editor);
      }
   else elm_object_part_content_set(panes, "right", app->editor);
   evas_object_show(app->editor);
   title_row = elm_box_add(app->editor);
   elm_box_horizontal_set(title_row, EINA_TRUE);
   elm_box_padding_set(title_row, ELM_SCALE_SIZE(8), 0);
   _endorse_pack(app->editor, title_row, EVAS_HINT_EXPAND, 0);

   app->title = _endorse_entry(app, title_row, EINA_TRUE);
   evas_object_size_hint_align_set(app->title, EVAS_HINT_FILL, 0.5);

   app->favourite_button = elm_button_add(title_row);
   elm_object_style_set(app->favourite_button, "endorse/icon");
   app->favourite_icon = elm_layout_add(app->favourite_button);
   evas_object_size_hint_min_set(app->favourite_icon, ELM_SCALE_SIZE(16), ELM_SCALE_SIZE(16));
   evas_object_size_hint_min_set(app->favourite_button, ELM_SCALE_SIZE(34), ELM_SCALE_SIZE(32));
   evas_object_smart_callback_add(app->favourite_button, "clicked", _endorse_favourite_clicked, app);
   _endorse_pack(title_row, app->favourite_button, 0, 0);
   evas_object_size_hint_align_set(app->favourite_button, 0.5, 0.5);

   app->description = _endorse_entry(app, app->editor, EINA_FALSE);
   app->tasks_view = _endorse_tasks_view_add(app);
   endorse_theme_editor_set(app);
   endorse_theme_cards_sync(app);

   footer = elm_box_add(root);
   elm_box_horizontal_set(footer, EINA_TRUE);
   _endorse_pack(root, footer, EVAS_HINT_EXPAND, 0);
   app->status = elm_label_add(footer);
   _endorse_pack(footer, app->status, EVAS_HINT_EXPAND, 0);
   app->grip = elm_label_add(footer);
   endorse_theme_label_set(app, app->grip, "◢", 11);
   evas_object_event_callback_add(app->grip, EVAS_CALLBACK_MOUSE_DOWN, _endorse_resize, app);
   _endorse_pack(footer, app->grip, 0, 0);
   app->footer = footer;
   app->root = root;
   app->footer_shown = EINA_TRUE;
   endorse_ui_footer_update(app);

   app->row_class = elm_genlist_item_class_new();
   app->row_class->item_style = "double_label";
   app->row_class->func.text_get = _endorse_row_text;
   app->row_class->func.content_get = _endorse_row_content;
   app->group_class = elm_genlist_item_class_new();
   app->group_class->item_style = "group_index";
   app->group_class->func.text_get = _endorse_group_text;

   _endorse_list_rebuild(app, NULL);
   app->date_timer = ecore_timer_add(60.0, _endorse_date_tick, app);
   app->theme_config_handler = ecore_event_handler_add(ELM_EVENT_CONFIG_ALL_CHANGED,
                                                       endorse_theme_config_changed, app);

   evas_object_resize(app->win, app->config->width > 0 ? app->config->width : ELM_SCALE_SIZE(820),
                       app->config->height > 0 ? app->config->height : ELM_SCALE_SIZE(540));
   elm_panes_content_left_min_relative_size_set(panes, 0.24);
   elm_panes_content_right_min_relative_size_set(panes, 0.42);
   elm_panes_content_left_size_set(panes, 0.30);
   evas_object_show(app->win);

   return EINA_TRUE;
}

void
endorse_ui_shutdown(Endorse *app)
{
   if (app->save_timer) ecore_timer_del(app->save_timer);
   if (app->date_timer) ecore_timer_del(app->date_timer);
   if (app->tasks_job) ecore_idler_del(app->tasks_job);
   if (app->theme_config_handler) ecore_event_handler_del(app->theme_config_handler);
   if (!elm_win_maximized_get(app->win))
      evas_object_geometry_get(app->win, NULL, NULL, &app->config->width, &app->config->height);
   if (app->dirty && !_endorse_save(app))
      fprintf(stderr, "%s\n", _("Could not save changes."));
   if (!endorse_config_save(app->config))
      fprintf(stderr, "%s\n", _("Could not save preferences."));

   if (app->shuffle) evas_object_del(app->shuffle);
   if (app->about) evas_object_del(app->about);
   evas_object_del(app->win);
   elm_genlist_item_class_free(app->row_class);
   elm_genlist_item_class_free(app->group_class);
}
