/* emit.c - writing Raicho textual IR. Every Flan value is an i64. */
#include "gen.h"

Str module_funcs, module_data;
static int nstrings;

/* one instruction without a result */
void ins(Ctx *c, const char *f, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  sput(&c->body, "  %s\n", buf);
}

