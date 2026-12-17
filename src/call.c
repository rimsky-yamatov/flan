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

static Func *instance(Func *f, Vec *env) {
  Str key = {0};
  sput(&key, "%p", (void *)f);
  for (int i = 0; i < env->n; i++) sput(&key, ",%s", type_name(((Bind *)env->d[i])->type));
  for (int i = 0; i < instances.n; i += 2)
    if (!strcmp(instances.d[i], key.d)) return instances.d[i + 1];
  Func *g = xalloc(sizeof *g);
  *g = *f;
  memset(&g->tparams, 0, sizeof g->tparams);
  g->tenv = *env;
  g->sym = NULL;
  push(&instances, key.d);
  push(&instances, g);
  declare_func(g);
  return g;
}

/* bind template parameters from explicit arguments, argument types, defaults */
static Func *specialise(Func *f, int n, Val *args, Vec *targs, Vec *tenv, int line) {
  Vec env = f->tenv;
  int base = env.n;
  Type *bound[16] = {0};
  if (f->tparams.n > 16) die(line, "too many template parameters");
  for (int i = 0; targs && i < targs->n && i < f->tparams.n; i++) bound[i] = resolve(targs->d[i], tenv, line);
  for (int i = 0; i < f->params.n && i < n; i++) {
    Param *p = f->params.d[i];
    for (int j = 0; j < f->tparams.n; j++) {
      Param *tp = f->tparams.d[j];
      if (!bound[j] && p->type->kind == Y_NAME && !strcmp(p->type->name, tp->name)) bound[j] = args[i].t;
    }
  }
  env.n = base;
  for (int j = 0; j < f->tparams.n; j++) {
    Param *tp = f->tparams.d[j];
    if (!bound[j] && tp->type) bound[j] = resolve(tp->type, &env, line);
    if (!bound[j]) return NULL;
    push(&env, bind(tp->name, bound[j]));
  }
  return instance(f, &env);
}

/* `def w:[r](<hoge>)`: take the parameter list of a matching `hoge` */
static Func *borrow(Func *f, int n, Val *args, int line) {
  Vec cands = {0};
  for (int i = 0; i < prog->funcs.n; i++) {
    Func *g = prog->funcs.d[i];
    if (!strcmp(g->name, f->borrow)) push(&cands, g);
  }
  Vec none = {0};
  Func *target = select_func(&cands, n, args, 0, NULL, &none, line);
  Str key = {0};
  sput(&key, "%p", (void *)f);
  for (int i = 0; i < n; i++) sput(&key, ",%s", type_name(args[i].t));
  for (int i = 0; i < instances.n; i += 2)
    if (!strcmp(instances.d[i], key.d)) return instances.d[i + 1];
  Func *g = xalloc(sizeof *g);
  *g = *f;
  g->borrow = NULL;
  g->sym = NULL;
  memset(&g->params, 0, sizeof g->params);
  for (int i = 0; i < n; i++) {
    Param *tp = target->params.d[i], *a = xalloc(sizeof *a);
    a->name = fmt("$arg%d", i);
    a->type = resolve(tp->type, &target->tenv, line);
    push(&g->params, a);
  }
  push(&instances, key.d);
  push(&instances, g);
  declare_func(g);
  return g;
}

/* cost of passing `args` to `f`, or -1 if impossible */
static int cost(Func *f, int n, Val *args) {
  int need = 0, sum = 0;
  for (int i = 0; i < f->params.n; i++)
    if (!((Param *)f->params.d[i])->def) need = i + 1;
  if (n < need || n > f->params.n) return -1;
  for (int i = 0; i < n; i++) {
    Type *t = resolve(((Param *)f->params.d[i])->type, &f->tenv, f->line);
    if (!convertible(args[i].t, t)) return -1;
    if (!same_type(args[i].t, t)) sum++;
  }
  return sum;
}

/* pick the cheapest matching overload; want_static < 0 accepts both */
Func *select_func(Vec *cands, int n, Val *args, int want_static, Vec *targs, Vec *tenv, int line) {
  Func *best = NULL;
  int bc = 1 << 30;
  const char *nm = cands->n ? ((Func *)cands->d[0])->name : "?";
  for (int i = 0; i < cands->n; i++) {
    Func *f = cands->d[i];
    if (f->owner && want_static >= 0 && f->is_static != want_static && strcmp(f->name, "@init")) continue;
    if (f->borrow) f = borrow(f, n, args, line);
    else if (f->tparams.n) f = specialise(f, n, args, targs, tenv, line);
    if (!f) continue;
    int k = cost(f, n, args);
    if (k >= 0 && k < bc) {
      best = f;
      bc = k;
    }
  }
  if (!best) die(line, "no matching function '%s' for %d argument(s)", nm, n);
  return best;
}

/* emit the call; methods go through the vtable */
Val invoke(Ctx *c, Func *f, Val *self, int n, Val *args, int line) {
  Val av[40];
  int m = 0;
  declare_func(f);
  if (f->owner && !f->is_static) {
    if (!self) die(line, "'%s' needs an object", f->name);
    av[m++] = *self;
  }
  for (int i = 0; i < f->params.n && m < 40; i++) {
    Param *p = f->params.d[i];
    Type *t = resolve(p->type, &f->tenv, line);
    Val v = i < n ? args[i] : gen_expr(c, p->def, t);
    v = convert(c, v, t, line);
    if (t->kind == Y_CLASS && t->mode == M_VALUE) {
      Val size = konst(c, t_int, v.t->cls->nslots * 8);
      Val two[2] = {v, size};
      v = call_named(c, t, "f___clone", 2, two);
    }
    av[m++] = v;
  }
  Type *ret = resolve(f->ret, &f->tenv, line);
  int virt = f->owner && !f->is_static && strcmp(f->name, "@init") && strcmp(f->name, "@del");
  if (!virt) return call_named(c, ret, f->sym, m, av);
  Val vt = load_at(c, offset(c, av[0], 0), t_int);
  Val fp = load_at(c, offset(c, vt, 8 * f->vslot), t_int);
  Val p = value(c, t_int, "inttoptr.ptr %s", fp.r);
  Str s = {0}, a = {0};
  for (int i = 0; i < m; i++) {
    sput(&s, "%si64", i ? ", " : "");
    sput(&a, "%s%s", i ? ", " : "", av[i].r);
  }
  return value(c, ret, "call_indirect %s, sig(%s) -> i64 cc=c(%s)", p.r, s.d, a.d);
}

/* evaluate arguments, expanding `$args` to all parameters */
static int gen_args(Ctx *c, Vec *list, Val *av) {
  int n = 0;
  for (int i = 0; i < list->n; i++) {
    Node *e = list->d[i];
    if (e->kind == E_ARGS) {
      if (!c->fn) die(e->line, "$args outside a function");
      for (int j = 0; j < c->fn->params.n && n < 32; j++) {
        Var *v = lookup(c, ((Param *)c->fn->params.d[j])->name);
        av[n++] = load_at(c, var_address(c, v), v->type);
      }
    } else {
      if (n >= 32) die(e->line, "too many arguments");
      av[n++] = gen_expr(c, e, NULL);
    }
  }
  return n;
}

/* builtins used by the runtime and `print` / `assert` */
static int builtin(Ctx *c, Node *e, const char *nm, Val *out) {
  Val a[32];
  if (strncmp(nm, "__", 2) && strcmp(nm, "print") && strcmp(nm, "assert")) return 0;
  int n = -1;
  if (!strcmp(nm, "print")) {
    n = gen_args(c, &e->list, a);
    if (n != 1) die(e->line, "print takes one argument");
    Val s = to_string(c, a[0], e->line);
    call_named(c, t_int, "f___print", 1, &s);
    *out = konst(c, t_void, 0);
    return 1;
  }
  if (!strcmp(nm, "assert")) {
    n = gen_args(c, &e->list, a);
    if (n != 1) die(e->line, "assert takes one argument");
    int ok = c->nlabel++, bad = c->nlabel++;
    branch(c, a[0], ok, bad);
    label(c, bad);
    Val line = konst(c, t_int, e->line);
    call_named(c, t_int, "f___fail", 1, &line);
    jump(c, ok);
    label(c, ok);
    *out = konst(c, t_void, 0);
    return 1;
  }
  if (!strcmp(nm, "__alloc") || !strcmp(nm, "__exit") || !strcmp(nm, "__peek") || !strcmp(nm, "__poke") ||
      !strcmp(nm, "__peekb") || !strcmp(nm, "__pokeb") || !strcmp(nm, "__write") || !strcmp(nm, "__addr"))
    n = gen_args(c, &e->list, a);
  if (n < 0) return 0;
  if (!strcmp(nm, "__alloc")) *out = call_named(c, t_int, "rt_alloc", 1, a);
  else if (!strcmp(nm, "__exit")) *out = call_named(c, t_int, "rt_exit", 1, a);
  else if (!strcmp(nm, "__addr")) { *out = a[0]; out->t = t_int; }
  else if (!strcmp(nm, "__peek")) *out = load_at(c, offset(c, a[0], 0), t_int);
  else if (!strcmp(nm, "__poke")) { store_at(c, offset(c, a[0], 0), a[1]); *out = a[1]; }
  else if (!strcmp(nm, "__peekb")) {
    Val p = offset(c, a[0], 0);
    Val b = value(c, t_int, "load.i8 %s", p.r);
    *out = value(c, t_int, "zext.i64 %s", b.r);
  } else if (!strcmp(nm, "__pokeb")) {
    Val p = offset(c, a[0], 0);
    Val b = value(c, t_int, "trunc.i8 %s", a[1].r);
    ins(c, "store.i8 %s, %s", p.r, b.r);
    *out = a[1];
  } else {
    Val one = konst(c, t_int, 1), p = offset(c, a[0], 0);
    *out = value(c, t_int, "call @rt_write(%s, %s, %s)", one.r, p.r, a[1].r);
  }
  return 1;
}

/* call a function object: the closure itself is the first argument */
static Val call_closure(Ctx *c, Node *e, Val fo) {
  Val av[33];
  Str s = {0}, a = {0};
  int n = gen_args(c, &e->list, av);
  Val fp = load_at(c, offset(c, fo, 0), t_int);
  Val p = value(c, t_int, "inttoptr.ptr %s", fp.r);
  sput(&s, "i64");
  sput(&a, "%s", fo.r);
  for (int i = 0; i < n; i++) {
    sput(&s, ", i64");
    sput(&a, ", %s", av[i].r);
  }
  Type *ret = fo.t->args.n ? fo.t->args.d[0] : t_void;
  return value(c, ret, "call_indirect %s, sig(%s) -> i64 cc=c(%s)", p.r, s.d, a.d);
}

/* run a fiber until its next yield, unless it already finished */
static Val resume(Ctx *c, Val fo) {
  int run = c->nlabel++, out = c->nlabel++;
  Val done = load_at(c, offset(c, fo, 16), t_bool);
  branch(c, done, out, run);
  label(c, run);
  Val fp = load_at(c, offset(c, fo, 0), t_int);
  Val p = value(c, t_int, "inttoptr.ptr %s", fp.r);
  ins(c, "%%r%d = call_indirect %s, sig(i64) -> i64 cc=c(%s)", c->nreg++, p.r, fo.r);
  jump(c, out);
  label(c, out);
  return konst(c, t_void, 0);
}

static void methods_named(Class *k, const char *nm, Vec *out) {
  for (; k && !out->n; k = k->base)
    for (int i = 0; i < k->methods.n; i++) {
      Func *f = k->methods.d[i];
      if (!strcmp(f->name, nm)) push(out, f);
    }
}

static Val call_method(Ctx *c, Node *e, Class *k, Val *self, const char *nm, int want_static) {
  Vec cands = {0};
  Val av[32];
  methods_named(k, nm, &cands);
  if (!cands.n) die(e->line, "%s has no method '%s'", k->name, nm);
  int n = gen_args(c, &e->list, av);
  Func *f = select_func(&cands, n, av, want_static, &e->targs, &c->tenv, e->line);
  return invoke(c, f, self, n, av, e->line);
}

/* `[T].@new:()`, `[T].@typeinfo:()` and static calls */
static Val call_static(Ctx *c, Node *e, Type *t, const char *nm) {
  if (!strcmp(nm, "@typeinfo")) {
    char *s = type_name(t);
    return str_lit(c, s, (int)strlen(s));
  }
  if (t->kind != Y_CLASS) die(e->line, "%s has no static '%s'", type_name(t), nm);
  if (!strcmp(nm, "@new")) {
    Val v = construct(c, t->cls, &e->list, e->line);
    Type *o = xalloc(sizeof *o);
    *o = *v.t;
    o->mode = M_OWNER;
    v.t = o;
    return v;
  }
  return call_method(c, e, t->cls, NULL, nm, 1);
}

/* `obj.name:()` on lists, fibers and objects */
static Val call_member(Ctx *c, Node *e) {
  Node *m = e->a;
  if (m->a->kind == E_TYPE) return call_static(c, e, resolve(m->a->type, &c->tenv, e->line), m->s);
  if (m->a->kind == E_SELF) {
    if (!c->cls) die(e->line, "[self] outside a class");
    Type *t = mktype(Y_CLASS, c->cls->name);
    t->cls = c->cls;
    return call_static(c, e, t, m->s);
  }
  Val o = gen_expr(c, m->a, NULL);
  if (o.t->kind == Y_FIBER && !strcmp(m->s, "resume")) return resume(c, o);
  if (o.t->kind == Y_LIST) {
    Val av[32];
    int n = gen_args(c, &e->list, av);
    Type *el = o.t->args.n ? o.t->args.d[0] : t_int;
    if (!strcmp(m->s, "Append") && n == 1) {
      Val two[2] = {o, convert(c, av[0], el, e->line)};
      call_named(c, t_void, "f___append", 2, two);
      return konst(c, t_void, 0);
    }
    if (!strcmp(m->s, "Count") && !n) return load_at(c, offset(c, o, 0), t_int);
    if (!strcmp(m->s, "At") && n == 1) {
      Val two[2] = {o, av[0]};
      Val p = call_named(c, t_int, "f___at", 2, two);
      return load_at(c, offset(c, p, 0), el);
    }
    die(e->line, "unknown list method '%s'", m->s);
  }
  if (o.t->kind != Y_CLASS) die(e->line, "%s has no method '%s'", type_name(o.t), m->s);
  return call_method(c, e, o.t->cls, &o, m->s, 0);
}

/* dispatch on the shape of the callee */
Val gen_call(Ctx *c, Node *e) {
  Node *f = e->a;
  Val av[32], out;
  if (f->kind == E_MEMBER) return call_member(c, e);
  if (f->kind != E_NAME) return call_closure(c, e, gen_expr(c, f, NULL));
  if (lookup(c, f->s)) return call_closure(c, e, gen_expr(c, f, NULL));
  if (builtin(c, e, f->s, &out)) return out;
  Vec cands = {0};
  if (c->cls) methods_named(c->cls, f->s, &cands);
  if (cands.n) {
    Var *self = lookup(c, "$this");
    Val sv;
    if (self) sv = load_at(c, var_address(c, self), self->type);
    int n = gen_args(c, &e->list, av);
    Func *m = select_func(&cands, n, av, self ? -1 : 1, &e->targs, &c->tenv, e->line);
    return invoke(c, m, self ? &sv : NULL, n, av, e->line);
  }
  for (int i = 0; i < prog->funcs.n; i++) {
    Func *g = prog->funcs.d[i];
    if (!strcmp(g->name, f->s)) push(&cands, g);
  }
  if (!cands.n) die(e->line, "unknown function '%s'", f->s);
  int n = gen_args(c, &e->list, av);
  Func *g = select_func(&cands, n, av, -1, &e->targs, &c->tenv, e->line);
  return invoke(c, g, NULL, n, av, e->line);
}
