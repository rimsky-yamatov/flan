/* class.c - classes, traits, templates, layout and construction */
#include "gen.h"

Vec classes;

Class *find_class(const char *name) {
  for (int i = 0; i < classes.n; i++) {
    Class *k = classes.d[i];
    if (!strcmp(k->name, name)) return k;
  }
  return NULL;
}

static Func *clone_method(Func *f, Class *owner, Vec *tenv) {
  Func *g = xalloc(sizeof *g);
  *g = *f;
  g->owner = owner;
  g->sym = NULL;
  g->tenv = *tenv;
  return g;
}

