#ifndef ENDORSE_INTL_H
#define ENDORSE_INTL_H

#include "endorse_build.h"
#include <libintl.h>
#include <locale.h>

#define _(text) dgettext("endorse", text)
#define N_(text) text

#endif
