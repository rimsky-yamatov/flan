/* call.c - overload resolution, templates and every form of call */
#include "gen.h"

static int nsyms;
static Vec instances; /* Func* */

