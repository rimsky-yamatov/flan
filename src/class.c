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

