/* func.c - functions, lambdas, fibers and the module as a whole */
#include "gen.h"

Program *prog;
Vec func_queue;
static int nlambdas;

/* parameters are stored into variables so they can be assigned */
static void param_var(Ctx *c, const char *name, Type *t, int reg) {
  Var *v = declare_var(c, name, t);
  ins(c, "store.i64 %s, %%p%d", var_address(c, v).r, reg);
}

void gen_function(Func *f) {
  Ctx c = {0};
  c.fn = f;
  c.cls = f->owner;
  c.tenv = f->tenv;
  c.brk = c.cont = -1;
  c.ret = resolve(f->ret, &f->tenv, f->line);
  int reg = 0;
  if (f->owner && !f->is_static) {
    Type *t = mktype(Y_CLASS, f->owner->name);
    t->cls = f->owner;
    t->mode = M_REF;
    param_var(&c, "$this", t, reg++);
  }
  for (int i = 0; i < f->params.n; i++) {
    Param *p = f->params.d[i];
    param_var(&c, p->name, resolve(p->type, &f->tenv, f->line), reg++);
  }
  gen_body(&c, &f->body);
  ins(&c, "unreachable");
  finish_func(&c, f->sym, reg);
}

static int has_yield(Vec *stmts) {
  for (int i = 0; i < stmts->n; i++) {
    Node *s = stmts->d[i];
    if (s->kind == S_YIELD) return 1;
    if (s->kind == S_IF || s->kind == S_WHILE || s->kind == S_FOR || s->kind == S_SWITCH)
      if (has_yield(&s->list) || has_yield(&s->alt)) return 1;
  }
  return 0;
}

/* jump to the point after the last yield, using the saved state number */
static void fiber_dispatch(Ctx *c) {
  sput(&c->body, "dispatch():\n");
  Val a = value(c, t_int, "slotaddr 0");
  Val env = load_at(c, a, t_int);
  Val state = load_at(c, offset(c, env, 8), t_int);
  for (int i = 1; i <= c->nstate; i++) {
    Val k = konst(c, t_int, i);
    Val eq = value(c, t_bool, "eq.i64 %s, %s", state.r, k.r);
    ins(c, "brif %s, R%d(), N%d()", eq.r, i, i);
    sput(&c->body, "N%d():\n", i);
  }
  ins(c, "br start()");
}

/* a lambda becomes a function taking its object: [code][state][done][vars] */
Val gen_lambda(Ctx *parent, Node *e, Type *want) {
  Func *f = e->fn;
  Ctx c = {0};
  char *sym = fmt("l%d", nlambdas++);
  c.parent = parent;
  c.is_lambda = 1;
  c.is_fiber = (want && want->kind == Y_FIBER) || has_yield(&f->body);
  c.cls = parent->cls;
  c.tenv = parent->tenv;
  c.fn = f;
  c.brk = c.cont = -1;
  c.ret = resolve(f->ret, &c.tenv, f->line);
  c.nslot = 1; /* slot 0 holds the object */
  ins(&c, "store.i64 %s, %%p0", value(&c, t_int, "slotaddr 0").r);
  if (c.is_fiber) {
    ins(&c, "br dispatch()");
    sput(&c.body, "start():\n");
  }
  for (int i = 0; i < f->params.n; i++) {
    Param *p = f->params.d[i];
    param_var(&c, p->name, resolve(p->type, &c.tenv, f->line), i + 1);
  }
  gen_body(&c, &f->body);
  ins(&c, "unreachable");
  if (c.is_fiber) fiber_dispatch(&c);
  finish_func(&c, sym, f->params.n + 1);

  Val size = konst(parent, t_int, 24 + 8 * c.nenv);
  Val obj = call_named(parent, t_int, "rt_alloc", 1, &size);
  Val fp = value(parent, t_int, "globaladdr @%s", sym);
  store_at(parent, offset(parent, obj, 0), value(parent, t_int, "ptrtoint.i64 %s", fp.r));
  for (int i = 0; i < c.captures.n; i++) {
    Var *outer = c.captures.d[i], *inner = c.capfields.d[i];
    Val x = load_at(parent, var_address(parent, outer), outer->type);
    store_at(parent, offset(parent, obj, 24 + 8 * inner->idx), x);
  }
  Type *t = mktype(c.is_fiber ? Y_FIBER : Y_FUNC, c.is_fiber ? "fiber" : "func_obj");
  push(&t->args, c.ret);
  obj.t = t;
  return obj;
}

static void unit_tests(Ctx *c) {
  for (int i = 0; i < classes.n; i++) {
    Class *k = classes.d[i];
    if (k->is_trait || k->tparams.n) continue;
    for (int j = 0; j < k->methods.n; j++) {
      Func *f = k->methods.d[j];
      if (!strcmp(f->name, "@unittest")) invoke(c, f, NULL, 0, NULL, f->line);
    }
  }
}

/* top-level statements become `main`; queued functions follow */
char *compile_program(Program *p, int unittest) {
  prog = p;
  for (int i = 0; i < p->classes.n; i++) push(&classes, p->classes.d[i]);
  for (int i = 0; i < classes.n; i++) {
    Class *k = classes.d[i];
    if (!k->tparams.n && !k->is_trait) layout_class(k);
  }
  for (int i = 0; i < p->funcs.n; i++) declare_func(p->funcs.d[i]);
  Ctx m = {0};
  m.is_main = 1;
  m.brk = m.cont = -1;
  m.ret = t_void;
  if (unittest) unit_tests(&m);
  for (int i = 0; i < p->main.n; i++) gen_stmt(&m, p->main.d[i]);
  destroy_from(&m, 0, NULL);
  ins(&m, "ret %s", value(&m, t_int, "iconst.i32 0").r);
  finish_func(&m, "main", 0);
  for (int i = 0; i < func_queue.n; i++) gen_function(func_queue.d[i]);
  emit_classes();
  Str out = {0};
  sput(&out, "%s%s%s", flan_runtime_ir, module_data.d ? module_data.d : "", module_funcs.d);
  return out.d;
}
