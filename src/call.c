/* call.c - overload resolution, templates and every form of call */
#include "gen.h"

static int nsyms;
static Vec instances; /* Func* */

/* give a function its symbol and put it on the code generation queue */
void declare_func(Func *f) {
  if (f->sym || f->tparams.n || f->borrow) return;
  if (!strncmp(f->name, "__", 2)) f->sym = fmt("f_%s", f->name);
  else f->sym = fmt("f%d", nsyms++);
  push(&func_queue, f);
}

