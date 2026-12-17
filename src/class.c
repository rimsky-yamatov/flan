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

/* `testTemplate<int>` is an ordinary class with its parameters bound */
Class *instantiate_class(Class *c, Vec *targs, Vec *tenv, int line) {
  Str key = {0};
  Vec env = {0};
  sput(&key, "%s<", c->name);
  for (int i = 0; i < c->tparams.n; i++) {
    Param *tp = c->tparams.d[i];
    Type *a = i < targs->n ? targs->d[i] : tp->type;
    if (!a) die(line, "missing template argument '%s' of %s", tp->name, c->name);
    a = resolve(a, tenv, line);
    push(&env, bind(tp->name, a));
    sput(&key, "%s%s", i ? "," : "", type_name(a));
  }
  sput(&key, ">");
  Class *k = find_class(key.d);
  if (k) return k;
  k = xalloc(sizeof *k);
  *k = *c;
  k->name = key.d;
  memset(&k->tparams, 0, sizeof k->tparams);
  memset(&k->methods, 0, sizeof k->methods);
  k->tenv = env;
  k->laid_out = 0;
  push(&classes, k);
  for (int i = 0; i < c->methods.n; i++) push(&k->methods, clone_method(c->methods.d[i], k, &env));
  return k;
}

static void add_field(Class *c, const char *name, Type *t, Node *def) {
  Var *v = xalloc(sizeof *v);
  v->name = fmt("%s", name);
  v->type = t;
  v->idx = c->layout.n;
  v->owned = def ? def->line : 0;
  push(&c->layout, v);
  push(&c->fields, def);
}

