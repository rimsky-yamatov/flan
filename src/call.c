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

