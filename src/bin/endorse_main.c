#include "endorse.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <string.h>

int
main(int argc, char **argv)
{
   Endorse app;
   int result;

   app = (Endorse){ 0 };
   result = 1;

   setlocale(LC_ALL, "");
   bindtextdomain("endorse", ENDORSE_LOCALE_DIR);
   bind_textdomain_codeset("endorse", "UTF-8");
   textdomain("endorse");

   if (argc == 2 && !strcmp(argv[1], "--version"))
      {
         puts("Endorse " ENDORSE_VERSION);
         return 0;
      }

   if (argc == 2 && !strcmp(argv[1], "--help"))
      {
         puts(_("Usage: endorse [--help | --version]"));
         return 0;
      }

   srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
   if (!elm_init(argc, argv)) return 1;

   if (endorse_config_init()) app.config = endorse_config_load();
   if (!app.config)
      fprintf(stderr, "%s\n", _("Unable to open Endorse data. Check whether Endorse is already running."));
   else if (endorse_ui_add(&app))
      {
         elm_run();
         endorse_ui_shutdown(&app);
         result = 0;
      }

   endorse_config_shutdown(app.config);
   elm_shutdown();

   return result;
}
