#include "endorse.h"
#include <Ecore_File.h>
#include <Eet.h>
#include <Efreet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static Eet_Data_Descriptor *_endorse_note_descriptor;
static Eet_Data_Descriptor *_endorse_config_descriptor;
static char *_endorse_config_path;
static char *_endorse_notes_path;
static int _endorse_config_lock = -1;
static int _endorse_state_lock = -1;
static unsigned long long _endorse_last_id;

static int
_endorse_lock_open(const char *path)
{
   int fd;

   fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);

   if (fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) < 0)
      {
         close(fd);
         return -1;
      }

   return fd;
}

Eina_Bool
endorse_config_init(void)
{
   Eet_Data_Descriptor_Class descriptor;
   const char *config_home;
   const char *state_home;
   const char *config_dir, *state_dir, *home;

   config_home = efreet_config_home_get();
   state_home = getenv("XDG_STATE_HOME");

   /* Efreet exposes config and data directories. Use the XDG state rule here. */
   if (!state_home || state_home[0] != '/')
      {
         home = eina_environment_home_get();
         if (!home || home[0] != '/') return EINA_FALSE;
         state_home = eina_slstr_printf("%s/.local/state", home);
      }
   if (!config_home) return EINA_FALSE;
   config_dir = eina_slstr_printf("%s/endorse", config_home);
   state_dir = eina_slstr_printf("%s/endorse", state_home);
   if (!ecore_file_mkpath(config_dir) || !ecore_file_mkpath(state_dir))
      return EINA_FALSE;

   _endorse_config_path = strdup(eina_slstr_printf("%s/endorse_config.eet", config_dir));
   _endorse_notes_path = strdup(eina_slstr_printf("%s/notes", state_dir));
   if (!_endorse_config_path || !_endorse_notes_path) return EINA_FALSE;

   _endorse_config_lock = _endorse_lock_open(eina_slstr_printf("%s/endorse.lock", config_dir));
   if (_endorse_config_lock < 0) return EINA_FALSE;
   _endorse_state_lock = _endorse_lock_open(eina_slstr_printf("%s/endorse_state.lock", state_dir));
   if (_endorse_state_lock < 0) return EINA_FALSE;
   if (mkdir(_endorse_notes_path, 0700) < 0 && errno != EEXIST) return EINA_FALSE;

   _endorse_last_id = (unsigned long long)(ecore_time_unix_get() * 1000000.0);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&descriptor, Endorse_Note);
   descriptor.func.str_alloc = NULL;
   descriptor.func.str_free = NULL;
   _endorse_note_descriptor = eet_data_descriptor_stream_new(&descriptor);
   if (!_endorse_note_descriptor) return EINA_FALSE;

   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "title", title, EET_T_STRING);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "description", description, EET_T_STRING);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "modified", modified, EET_T_LONG_LONG);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "favourite", favourite, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "kind", kind, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_note_descriptor, Endorse_Note, "tasks", tasks_text, EET_T_STRING);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&descriptor, Endorse_Config);
   _endorse_config_descriptor = eet_data_descriptor_stream_new(&descriptor);
   if (!_endorse_config_descriptor) return EINA_FALSE;

   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_config_descriptor, Endorse_Config, "theme", theme, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_config_descriptor, Endorse_Config, "width", width, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(_endorse_config_descriptor, Endorse_Config, "height", height, EET_T_INT);

   return EINA_TRUE;
}

static void *
_endorse_eet_read(const char *path, Eet_Data_Descriptor *descriptor, const char *key)
{
   Eet_File *file;
   void *value;

   file = eet_open(path, EET_FILE_MODE_READ);

   if (!file) return NULL;
   value = eet_data_read(file, descriptor, key);
   eet_close(file);

   return value;
}

static Eina_Bool
_endorse_eet_write(const char *path, Eet_Data_Descriptor *descriptor, const char *key,
                   const void *value)
{
   char *temporary;
   Eina_Bool saved;
   Eet_File *file;
   int fd;

   temporary = strdup(eina_slstr_printf("%s.XXXXXX", path));
   saved = EINA_FALSE;

   if (!temporary) return EINA_FALSE;

   fd = mkstemp(temporary);
   if (fd >= 0)
      {
         close(fd);
         file = eet_open(temporary, EET_FILE_MODE_WRITE);
         if (file)
            {
               saved = eet_data_write(file, descriptor, key, value, 1) > 0;
               saved = (eet_close(file) == EET_ERROR_NONE) && saved;
               if (saved) saved = rename(temporary, path) == 0;
            }
         if (!saved) unlink(temporary);
      }

   free(temporary);
   return saved;
}

/* TASKS-LIST: tasks are stored as text in the note file ("tasks" field):
 * one line per task, first char = depth (0 task, 1 subtask), second = state (x done, - open). */
Endorse_Task *
endorse_task_new(const char *text)
{
   Endorse_Task *task;

   task = calloc(1, sizeof(*task));
   if (!task) return NULL;
   task->text = strdup(text ? text : "");
   if (!task->text)
      {
         free(task);
         return NULL;
      }
   return task;
}

void
endorse_task_free(Endorse_Task *task)
{
   Endorse_Task *sub;

   if (!task) return;
   EINA_LIST_FREE(task->subtasks, sub) endorse_task_free(sub);
   free(task->text);
   free(task);
}

static void
_endorse_tasks_encode_one(Eina_Strbuf *buffer, const Endorse_Task *task, char depth)
{
   const char *text;

   eina_strbuf_append_char(buffer, depth);
   eina_strbuf_append_char(buffer, task->done ? 'x' : '-');
   for (text = task->text ? task->text : ""; *text; ++text)
      eina_strbuf_append_char(buffer, (*text == '\n' || *text == '\r') ? ' ' : *text);
   eina_strbuf_append_char(buffer, '\n');
}

static void
_endorse_tasks_encode(Endorse_Note *note)
{
   Eina_Strbuf *buffer;
   const Eina_List *iterator, *sub_iterator;
   const Endorse_Task *task, *sub;

   free(note->tasks_text);
   note->tasks_text = NULL;
   if (note->kind != ENDORSE_NOTE_TASKS) return;

   buffer = eina_strbuf_new();
   if (!buffer) return;
   EINA_LIST_FOREACH(note->tasks, iterator, task)
      {
         _endorse_tasks_encode_one(buffer, task, '0');
         EINA_LIST_FOREACH(task->subtasks, sub_iterator, sub)
            _endorse_tasks_encode_one(buffer, sub, '1');
      }
   note->tasks_text = eina_strbuf_string_steal(buffer);
   eina_strbuf_free(buffer);
}

static void
_endorse_tasks_decode(Endorse_Note *note)
{
   char *copy, *line, *next;
   Endorse_Task *task, *last;

   if (note->kind != ENDORSE_NOTE_TASKS || !note->tasks_text) return;
   copy = strdup(note->tasks_text);
   if (!copy) return;

   last = NULL;
   for (line = copy; line && *line; line = next)
      {
         next = strchr(line, '\n');
         if (next) *next++ = '\0';
         if (strlen(line) < 2) continue;
         task = endorse_task_new(line + 2);
         if (!task) continue;
         task->done = line[1] == 'x';
         if (line[0] == '1' && last) last->subtasks = eina_list_append(last->subtasks, task);
         else
            {
               note->tasks = eina_list_append(note->tasks, task);
               last = task;
            }
      }
   free(copy);
}

static const char *
_endorse_note_path(unsigned long long id)
{
   return eina_slstr_printf("%s/endorse_note_%020llu.eet", _endorse_notes_path, id);
}

Eina_Bool
endorse_note_save(Endorse_Note *note)
{
   if (!note->id)
      {
         if (_endorse_last_id == ULLONG_MAX - 1) return EINA_FALSE;
         note->id = ++_endorse_last_id;
      }

   _endorse_tasks_encode(note);
   if (!_endorse_eet_write(_endorse_note_path(note->id),
                           _endorse_note_descriptor, "note", note))
      return EINA_FALSE;

   note->dirty = EINA_FALSE;
   return EINA_TRUE;
}

Eina_Bool
endorse_note_delete(const Endorse_Note *note)
{
   if (unlink(_endorse_note_path(note->id)) == 0) return EINA_TRUE;
   return errno == ENOENT;
}

Eina_Bool
endorse_config_save(const Endorse_Config *config)
{
   return _endorse_eet_write(_endorse_config_path, _endorse_config_descriptor, "endorse", config);
}

static void
_endorse_config_free(Endorse_Config *config)
{
   Endorse_Note *note;
   if (!config) return;
   EINA_LIST_FREE(config->notes, note) endorse_note_free(note);
   free(config);
}

static int
_endorse_newest_first(const void *data1, const void *data2)
{
   const Endorse_Note *note1;
   const Endorse_Note *note2;

   note1 = data1;
   note2 = data2;

   return (note1->id < note2->id) - (note1->id > note2->id);
}

Endorse_Config *
endorse_config_load(void)
{
   Endorse_Config *config;
   struct dirent *entry;
   struct stat info;
   DIR *directory;
   Endorse_Note *note;
   const char *id_text;
   char *end;
   unsigned long long id;

   directory = opendir(_endorse_notes_path);
   if (!directory) return NULL;

   if (stat(_endorse_config_path, &info) == 0)
      config = _endorse_eet_read(_endorse_config_path, _endorse_config_descriptor, "endorse");
   else
      {
         config = errno == ENOENT ? calloc(1, sizeof(Endorse_Config)) : NULL;
         if (config) config->theme = ENDORSE_THEME_DEFAULT;
      }
   if (!config)
      {
         closedir(directory);
         return NULL;
      }

   for (;;)
      {
         errno = 0;
         entry = readdir(directory);
         if (!entry)
            {
               if (errno)
                  {
                     _endorse_config_free(config);
                     config = NULL;
                  }
               break;
            }

         if (strncmp(entry->d_name, "endorse_note_", sizeof("endorse_note_") - 1))
            continue;
         id_text = entry->d_name + sizeof("endorse_note_") - 1;
         if (strspn(id_text, "0123456789") != 20) continue;
         id = strtoull(id_text, &end, 10);
         if (errno || !id || id == ULLONG_MAX || strcmp(end, ".eet")) continue;
         if (id > _endorse_last_id) _endorse_last_id = id;

         note = _endorse_eet_read(_endorse_note_path(id),
                                  _endorse_note_descriptor, "note");
         if (!note)
            {
               fprintf(stderr, _("Could not read note file %s.\n"), entry->d_name);
               continue;
            }
         note->id = id;
         _endorse_tasks_decode(note);
         config->notes = eina_list_prepend(config->notes, note);
      }

   closedir(directory);
   if (config) config->notes = eina_list_sort(config->notes, 0, _endorse_newest_first);

   return config;
}

void
endorse_note_free(Endorse_Note *note)
{
   Endorse_Task *task;

   if (!note) return;

   EINA_LIST_FREE(note->tasks, task) endorse_task_free(task);
   free(note->tasks_text);
   free(note->title);
   free(note->description);
   free(note);
}

void
endorse_config_shutdown(Endorse_Config *config)
{
   _endorse_config_free(config);
   if (_endorse_config_descriptor) eet_data_descriptor_free(_endorse_config_descriptor);
   if (_endorse_note_descriptor) eet_data_descriptor_free(_endorse_note_descriptor);

   if (_endorse_state_lock >= 0) close(_endorse_state_lock);
   if (_endorse_config_lock >= 0) close(_endorse_config_lock);

   free(_endorse_notes_path);
   free(_endorse_config_path);
}
