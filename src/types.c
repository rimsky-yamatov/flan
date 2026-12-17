/* types.c - static types, resolution and conversions */
#include "gen.h"

static Type ti = {Y_INT, 0, "int", {0}, 0}, tf = {Y_FLOAT, 0, "float", {0}, 0},
            tb = {Y_BOOL, 0, "bool", {0}, 0}, ts = {Y_STR, 0, "stringliteral", {0}, 0},
            tv = {Y_VOID, 0, "void", {0}, 0}, tn = {Y_NULL, 0, "null", {0}, 0};
Type *t_int = &ti, *t_float = &tf, *t_bool = &tb, *t_str = &ts, *t_void = &tv, *t_null = &tn;

Bind *bind(const char *name, Type *t) {
  Bind *b = xalloc(sizeof *b);
  b->name = fmt("%s", name);
  b->type = t;
  return b;
}

/* turn a written type into a concrete one, substituting template parameters */
Type *resolve(Type *t, Vec *tenv, int line) {
  if (t->kind == Y_NAME) {
    for (int i = tenv ? tenv->n - 1 : -1; i >= 0; i--) {
      Bind *b = tenv->d[i];
      if (!strcmp(b->name, t->name)) {
        Type *r = xalloc(sizeof *r);
        *r = *b->type;
        if (t->mode != M_VALUE) r->mode = t->mode;
        return r;
      }
    }
    Class *k = find_class(t->name);
    if (!k) die(line, "unknown type '%s'", t->name);
    if (k->tparams.n) k = instantiate_class(k, &t->args, tenv, line);
    layout_class(k);
    Type *r = mktype(Y_CLASS, k->name);
    r->mode = t->mode;
    r->cls = k;
    return r;
  }
  if (!t->args.n) return t;
  Type *r = xalloc(sizeof *r);
  *r = *t;
  memset(&r->args, 0, sizeof r->args);
  for (int i = 0; i < t->args.n; i++) push(&r->args, resolve(t->args.d[i], tenv, line));
  return r;
}

/* printable name, also used as the key of template instances */
char *type_name(Type *t) {
  if (t->kind == Y_LIST && t->args.n) return fmt("list<%s>", type_name(t->args.d[0]));
  if (t->kind == Y_FUNC && t->args.n) return fmt("%s<%s>", t->name, type_name(t->args.d[0]));
  return t->name ? t->name : "?";
}

int is_subclass(Class *a, Class *b) {
  for (; a; a = a->base)
    if (a == b) return 1;
  return 0;
}

int same_type(Type *a, Type *b) {
  if (a->kind != b->kind) return 0;
  if (a->kind == Y_CLASS) return a->cls == b->cls;
  if (a->kind == Y_LIST && a->args.n && b->args.n) return same_type(a->args.d[0], b->args.d[0]);
  return 1;
}

/* implicit conversions allowed by the language */
int convertible(Type *from, Type *to) {
  if (to->kind == Y_AUTO) return 1;
  if (from->kind == Y_INT && to->kind == Y_FLOAT) return 1;
  if (from->kind == Y_NULL) return to->kind == Y_CLASS && to->mode != M_VALUE;
  if (from->kind == Y_CLASS && to->kind == Y_CLASS) return is_subclass(from->cls, to->cls);
  if (to->kind == Y_FIBER) return from->kind == Y_FIBER || from->kind == Y_FUNC;
  return same_type(from, to);
}

Val convert(Ctx *c, Val v, Type *to, int line) {
  if (!convertible(v.t, to)) die(line, "cannot convert %s to %s", type_name(v.t), type_name(to));
  if (v.t->kind == Y_INT && to->kind == Y_FLOAT) {
    Val d = value(c, to, "sitofp.f64 %s", v.r);
    return value(c, to, "bitcast.i64 %s", d.r);
  }
  if (to->kind != Y_AUTO) v.t = to;
  return v;
}

Val to_string(Ctx *c, Val v, int line) {
  Val r;
  if (v.t->kind == Y_STR) return v;
  if (v.t->kind == Y_INT || v.t->kind == Y_FLOAT) {
    Vec cands = {0};
    for (int i = 0; i < prog->funcs.n; i++) {
      Func *f = prog->funcs.d[i];
      if (!strcmp(f->name, v.t->kind == Y_INT ? "__itoa" : "__ftoa")) push(&cands, f);
    }
    r = invoke(c, cands.d[0], NULL, 1, &v, line);
  } else if (v.t->kind == Y_BOOL) {
    Val a = str_lit(c, "true", 4), b = str_lit(c, "false", 5);
    Val z = value(c, t_bool, "ne.i64 %s, 0", v.r);
    r = value(c, t_str, "select.i64 %s, %s, %s", z.r, a.r, b.r);
  } else {
    die(line, "cannot convert %s to string", type_name(v.t));
  }
  r.t = t_str;
  return r;
}
