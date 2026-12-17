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

/* copy the members of every `has` trait into the class */
static void apply_traits(Class *c, Vec *fields, Vec *methods) {
  for (int i = 0; i < c->has.n; i++) {
    Type *ref = c->has.d[i];
    Class *tr = find_class(ref->name);
    if (!tr || !tr->is_trait) die(c->line, "unknown trait '%s'", ref->name);
    Vec env = c->tenv;
    for (int j = 0; j < tr->tparams.n && j < ref->args.n; j++) {
      Param *tp = tr->tparams.d[j];
      push(&env, bind(tp->name, resolve(ref->args.d[j], &c->tenv, c->line)));
    }
    c->tenv = env;
    for (int j = 0; j < tr->fields.n; j++) push(fields, tr->fields.d[j]);
    for (int j = 0; j < tr->methods.n; j++) push(methods, clone_method(tr->methods.d[j], c, &env));
  }
}

static int same_signature(Func *a, Func *b) {
  if (strcmp(a->name, b->name) || a->params.n != b->params.n) return 0;
  for (int i = 0; i < a->params.n; i++) {
    Param *x = a->params.d[i], *y = b->params.d[i];
    if (!same_type(resolve(x->type, &a->tenv, a->line), resolve(y->type, &b->tenv, b->line))) return 0;
  }
  return 1;
}

/* assign vtable slots, reusing the slot of an overridden method */
static void build_vtable(Class *c) {
  if (c->base)
    for (int i = 0; i < c->base->vtable.n; i++) push(&c->vtable, c->base->vtable.d[i]);
  for (int i = 0; i < c->methods.n; i++) {
    Func *f = c->methods.d[i];
    declare_func(f);
    if (f->is_static || f->tparams.n || f->borrow) continue;
    int slot = -1;
    for (int j = 0; j < c->vtable.n; j++)
      if (same_signature(c->vtable.d[j], f)) slot = j;
    if (slot < 0) {
      if (f->is_override) die(f->line, "'%s' is marked override but overrides nothing", f->name);
      slot = c->vtable.n;
      push(&c->vtable, f);
    }
    c->vtable.d[slot] = f;
    f->vslot = slot;
  }
}

/* fields: [vtable][alive flag][inherited fields][own fields] */
void layout_class(Class *c) {
  if (c->laid_out) return;
  c->laid_out = 1;
  Vec fields = {0}, methods = c->methods, own = c->fields;
  memset(&c->fields, 0, sizeof c->fields);
  if (c->base_name) {
    c->base = find_class(c->base_name);
    if (!c->base || c->base == c) die(c->line, "unknown base class '%s'", c->base_name);
    layout_class(c->base);
    for (int i = 0; i < c->base->layout.n; i++) {
      Var *v = c->base->layout.d[i];
      add_field(c, v->name, v->type, c->base->fields.d[i]);
    }
  }
  memset(&c->methods, 0, sizeof c->methods);
  for (int i = 0; i < methods.n; i++) push(&c->methods, methods.d[i]);
  apply_traits(c, &fields, &c->methods);
  for (int i = 0; i < own.n; i++) push(&fields, own.d[i]);
  for (int i = 0; i < fields.n; i++) {
    Node *d = fields.d[i];
    add_field(c, d->s, resolve(d->type, &c->tenv, d->line), d);
  }
  c->nslots = c->layout.n + 2;
  c->vsym = fmt("vt%d", classes.n * 1000 + c->line);
  for (int i = 0; i < classes.n; i++)
    if (classes.d[i] == c) c->vsym = fmt("vt%d", i);
  build_vtable(c);
}

Var *find_field(Class *c, const char *name, int *off) {
  for (int i = c->layout.n - 1; i >= 0; i--) {
    Var *v = c->layout.d[i];
    if (!strcmp(v->name, name)) {
      *off = 16 + 8 * i;
      return v;
    }
  }
  return NULL;
}

/* one read-only vtable per class, filled by relocations */
void emit_classes(void) {
  for (int i = 0; i < classes.n; i++) {
    Class *c = classes.d[i];
    if (!c->laid_out || c->is_trait) continue;
    int n = c->vtable.n ? c->vtable.n : 1;
    sput(&module_data, "global @%s: [%d x i8] align=8 = bytes(\"", c->vsym, n * 8);
    for (int j = 0; j < n * 8; j++) sput(&module_data, "00");
    sput(&module_data, "\")");
    for (int j = 0; j < c->vtable.n; j++) {
      Func *f = c->vtable.d[j];
      sput(&module_data, " reloc(%d, @%s, 0)", j * 8, f->sym);
    }
    sput(&module_data, "\n");
  }
}

static void init_fields(Ctx *c, Class *k, Val obj) {
  for (int i = 0; i < k->layout.n; i++) {
    Var *v = k->layout.d[i];
    Node *d = k->fields.d[i];
    Val x;
    Vec env = c->tenv;
    c->tenv = k->tenv;
    if (d->a) x = convert(c, gen_expr(c, d->a, v->type), v->type, d->line);
    else if (v->type->kind == Y_STR) x = str_lit(c, "", 0);
    else if (v->type->kind == Y_LIST) x = call_named(c, v->type, "f___listnew", 0, NULL);
    else if (v->type->kind == Y_CLASS && v->type->mode == M_VALUE) {
      Vec none = {0};
      x = construct(c, v->type->cls, &none, d->line);
    } else x = konst(c, v->type, 0);
    c->tenv = env;
    store_at(c, offset(c, obj, 16 + 8 * i), x);
  }
}

/* allocate, set the header, initialise fields, run @init */
Val construct(Ctx *c, Class *k, Vec *args, int line) {
  layout_class(k);
  Val size = konst(c, t_int, k->nslots * 8);
  Val obj = call_named(c, t_int, "rt_alloc", 1, &size);
  Val vt = value(c, t_int, "globaladdr @%s", k->vsym);
  store_at(c, offset(c, obj, 0), value(c, t_int, "ptrtoint.i64 %s", vt.r));
  store_at(c, offset(c, obj, 8), konst(c, t_int, 1));
  init_fields(c, k, obj);
  Type *t = mktype(Y_CLASS, k->name);
  t->cls = k;
  obj.t = t;
  Vec inits = {0};
  for (Class *s = k; s && !inits.n; s = s->base)
    for (int i = 0; i < s->methods.n; i++) {
      Func *f = s->methods.d[i];
      if (!strcmp(f->name, "@init")) push(&inits, f);
    }
  if (inits.n) {
    Val av[32];
    int n = 0;
    for (int i = 0; i < args->n && n < 32; i++) av[n++] = gen_expr(c, args->d[i], NULL);
    Func *f = select_func(&inits, n, av, 0, NULL, &c->tenv, line);
    invoke(c, f, &obj, n, av, line);
  } else if (args->n) {
    die(line, "%s has no constructor taking arguments", k->name);
  }
  return obj;
}
