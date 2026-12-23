#ifndef ENDORSE_H
#define ENDORSE_H

#include <Elementary.h>
#include <time.h>
#include "endorse_intl.h"

typedef enum
{
   ENDORSE_NOTE_TEXT,
   ENDORSE_NOTE_TASKS
} Endorse_Note_Kind;

typedef struct _Endorse_Task
{
   char *text;
   Eina_Bool done;
   Eina_List *subtasks; /* Endorse_Task, one level only */
   Eina_Bool expanded;  /* TASKS-ACCORDION: subtasks section open (not saved) */
} Endorse_Task;

typedef struct
{
   char *title;
   char *description;
   long long modified;
   unsigned long long id;
   Eina_Bool dirty;
   int favourite;
   int kind;          /* TASKS-LIST: Endorse_Note_Kind */
   char *tasks_text;  /* stored form of the tasks */
   Eina_List *tasks;  /* Endorse_Task */
} Endorse_Note;

typedef enum
{
   ENDORSE_THEME_POST_IT,
   ENDORSE_THEME_PARCHMENT,
   ENDORSE_THEME_BLUE_HOUR,
   ENDORSE_THEME_ECLAIR_CLASSIC,
   ENDORSE_THEME_GANT,
   ENDORSE_THEME_NOCTURNE,
   ENDORSE_THEME_FOLIO,
   ENDORSE_THEME_FREQUENCY,
   ENDORSE_THEME_VOLTAGE,
   ENDORSE_THEME_UNDERTOW,
   ENDORSE_THEME_DEFAULT,
   ENDORSE_THEME_MIDNIGHT,
   ENDORSE_THEME_CLARITY,
   ENDORSE_THEME_COUNT
} Endorse_Theme;

typedef struct
{
   Eina_List *notes;
   int theme;
   int width, height;
} Endorse_Config;

typedef struct
{
   Endorse_Config *config;
   Evas_Object *win, *frame, *list, *title, *description, *editor;
   Evas_Object *menu, *about, *popup, *status;
   Evas_Object *shuffle, *shuffle_frame, *shuffle_title, *shuffle_description;
   unsigned long long last_shuffled;
   Evas_Object *sidebar_label, *grip, *maximize;
   Evas_Object *card_list, *card_editor;
   Evas_Object *tasks_view;
   Ecore_Idler *tasks_job;
   Eina_Bool tasks_mode;
   Evas_Object *footer, *root;
   Eina_Bool footer_shown, status_shown;
   Evas_Object *header_bar, *window_buttons;
   Evas_Object *favourite_button, *favourite_icon;
   Elm_Genlist_Item_Class *row_class, *group_class;
   Elm_Object_Item *selected_item;
   Endorse_Note *selected;
   Ecore_Timer *save_timer, *date_timer;
   Ecore_Event_Handler *theme_config_handler;
   time_t list_day;
   Eina_Bool loading, dirty, rebuilding, list_needs_sort;
} Endorse;

Eina_Bool endorse_config_init(void);
Endorse_Config *endorse_config_load(void);
Eina_Bool endorse_config_save(const Endorse_Config *config);
void endorse_config_shutdown(Endorse_Config *config);
Eina_Bool endorse_note_save(Endorse_Note *note);
Eina_Bool endorse_note_delete(const Endorse_Note *note);
void endorse_note_free(Endorse_Note *note);
Eina_Bool endorse_ui_add(Endorse *app);
void endorse_ui_shutdown(Endorse *app);
const char *endorse_theme_name_get(Endorse_Theme theme);
Evas_Object *endorse_theme_swatch_add(Evas_Object *parent, Endorse_Theme theme);
Eina_Bool endorse_theme_set(Endorse *app, Endorse_Theme theme);
Eina_Bool endorse_theme_config_changed(void *data, int type, void *event);
void endorse_theme_animate(Evas_Object *frame);
void endorse_theme_window_bind(Evas_Object *window, Evas_Object *frame, Eina_Bool custom_controls);
void endorse_theme_window_state_set(Evas_Object *window, Evas_Object *frame, Eina_Bool custom_controls);
Eina_Bool endorse_theme_icon_set(Evas_Object *icon, const char *name);
Eina_Bool endorse_theme_layout_set(Evas_Object *layout, Endorse_Theme theme);
Eina_Bool endorse_theme_native(int theme);
Evas_Object *endorse_theme_card_add(Evas_Object *parent);
void endorse_theme_cards_sync(Endorse *app);
Evas_Object *endorse_theme_task_card_add(Evas_Object *parent);
void endorse_theme_entry_set(Endorse *app, Evas_Object *entry, Eina_Bool bold);
void endorse_theme_editor_set(Endorse *app);
void endorse_theme_label_set(Endorse *app, Evas_Object *label, const char *text, int size);
void endorse_theme_entry_extra_set(Endorse *app, Evas_Object *entry, const char *extra);
void endorse_tasks_refresh(Endorse *app);
void endorse_ui_footer_update(Endorse *app);
Evas_Object *endorse_theme_check_add(Evas_Object *parent);
void endorse_ui_note_touched(Endorse *app);
Endorse_Task *endorse_task_new(const char *text);
void endorse_task_free(Endorse_Task *task);
void endorse_about_show(Endorse *app);
Eina_Bool endorse_shuffle_show(Endorse *app);
void endorse_shuffle_theme_apply(Endorse *app);

#endif
