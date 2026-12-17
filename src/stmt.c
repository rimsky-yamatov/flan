/* stmt.c - statements */
#include "gen.h"

/* run @del for the value and owner objects declared since `mark` */
void destroy_from(Ctx *c, int mark, Var *keep) {
  for (int i = c->vars.n - 1; i >= mark; i--) {
    Var *v = c->vars.d[i];
    if (v == keep || !v->owned || v->type->kind != Y_CLASS) continue;
    Func *del = NULL;
    for (Class *k = v->type->cls; k && !del; k = k->base)
      for (int j = 0; j < k->methods.n; j++) {
        Func *f = k->methods.d[j];
        if (!strcmp(f->name, "@del")) del = f;
      }
    if (!del) continue;
    Val o = load_at(c, var_address(c, v), v->type);
    int live = c->nlabel++, out = c->nlabel++;
    branch(c, o, live, out);
    label(c, live);
    invoke(c, del, &o, 0, NULL, del->line);
    store_at(c, offset(c, o, 8), konst(c, t_int, 0));
    jump(c, out);
    label(c, out);
  }
}

static Val clone_object(Ctx *c, Val v) {
  Val two[2] = {v, konst(c, t_int, v.t->cls->nslots * 8)};
  return call_named(c, v.t, "f___clone", 2, two);
}

/* the value of a variable declared without an initialiser */
static Val default_value(Ctx *c, Type *t, int line) {
  if (t->kind == Y_STR) return str_lit(c, "", 0);
  if (t->kind == Y_LIST) return call_named(c, t, "f___listnew", 0, NULL);
  if (t->kind == Y_CLASS && t->mode == M_VALUE) {
    Vec none = {0};
    return construct(c, t->cls, &none, line);
  }
  return konst(c, t, 0);
}

static void var_stmt(Ctx *c, Node *s) {
  Type *t = resolve(s->type, &c->tenv, s->line);
  Val v;
  if (!s->a) {
    if (t->kind == Y_AUTO) die(s->line, "auto needs an initialiser");
    v = default_value(c, t, s->line);
  } else {
    v = gen_expr(c, s->a, t);
    if (t->kind == Y_AUTO) t = v.t;
    if (t->kind == Y_CLASS && t->mode == M_VALUE && v.t->kind != Y_CLASS) {
      Vec one = {0};
      push(&one, s->a);
      v = construct(c, t->cls, &one, s->line);
    } else if (t->kind == Y_CLASS && t->mode == M_VALUE && (s->a->kind == E_NAME || s->a->kind == E_MEMBER)) {
      v = clone_object(c, convert(c, v, t, s->line));
    } else if (t->kind == Y_FUNC && v.t->kind == Y_FUNC) {
      t = v.t;
    } else {
      v = convert(c, v, t, s->line);
    }
  }
  Var *var = declare_var(c, s->s, t);
  var->owned = t->kind == Y_CLASS && (t->mode == M_VALUE || t->mode == M_OWNER);
  store_at(c, var_address(c, var), v);
}

/* `=` writes through references; `:=` rebinds them */
static void assign_stmt(Ctx *c, Node *s) {
  Val addr = gen_address(c, s->a);
  Type *t = addr.t;
  if (!strcmp(s->s, ":=")) {
    store_at(c, addr, convert(c, gen_expr(c, s->b, t), t, s->line));
    return;
  }
  if (!strcmp(s->s, "<-")) {
    /* initialising a member: value objects are copied, references bound */
    Val v = convert(c, gen_expr(c, s->b, t), t, s->line);
    if (t->kind == Y_CLASS && t->mode == M_VALUE && (s->b->kind == E_NAME || s->b->kind == E_MEMBER))
      v = clone_object(c, v);
    store_at(c, addr, v);
    return;
  }
  if (!strcmp(s->s, "=") && t->kind == Y_CLASS) {
    Val src = convert(c, gen_expr(c, s->b, t), t, s->line);
    Val dst = load_at(c, addr, t);
    Val n = konst(c, t_int, (t->cls->nslots - 2) * 8);
    ins(c, "memcpy %s, %s, %s", offset(c, dst, 16).r, offset(c, src, 16).r, n.r);
    return;
  }
  Node *rhs = s->b;
  if (strcmp(s->s, "=")) {
    Node *bin = xalloc(sizeof *bin);
    bin->kind = E_BIN;
    bin->line = s->line;
    bin->s = fmt("%c", s->s[0]);
    bin->a = s->a;
    bin->b = s->b;
    rhs = bin;
  }
  store_at(c, addr, convert(c, gen_expr(c, rhs, t), t, s->line));
}

static void swap_stmt(Ctx *c, Node *s) {
  Val a = gen_address(c, s->a), b = gen_address(c, s->b);
  if (!same_type(a.t, b.t)) die(s->line, "swap needs equal types");
  Val x = load_at(c, a, a.t), y = load_at(c, b, b.t);
  store_at(c, a, y);
  store_at(c, b, x);
}

static void if_stmt(Ctx *c, Node *s) {
  int yes = c->nlabel++, no = c->nlabel++, out = c->nlabel++;
  branch(c, convert(c, gen_expr(c, s->a, t_bool), t_bool, s->line), yes, no);
  label(c, yes);
  gen_block(c, &s->list);
  jump(c, out);
  label(c, no);
  gen_block(c, &s->alt);
  jump(c, out);
  label(c, out);
}

static void loop_body(Ctx *c, Vec *body, int brk, int cont) {
  int b = c->brk, n = c->cont, m = c->loopmark;
  c->brk = brk;
  c->cont = cont;
  c->loopmark = c->vars.n;
  gen_block(c, body);
  c->brk = b;
  c->cont = n;
  c->loopmark = m;
}

static void while_stmt(Ctx *c, Node *s) {
  int head = c->nlabel++, body = c->nlabel++, out = c->nlabel++;
  jump(c, head);
  label(c, head);
  branch(c, convert(c, gen_expr(c, s->a, t_bool), t_bool, s->line), body, out);
  label(c, body);
  loop_body(c, &s->list, out, head);
  jump(c, head);
  label(c, out);
}

/* `for x in list` or `for i in n` */
static void for_stmt(Ctx *c, Node *s) {
  int head = c->nlabel++, body = c->nlabel++, next = c->nlabel++, out = c->nlabel++;
  int mark = c->vars.n;
  Val src = gen_expr(c, s->a, NULL);
  int list = src.t->kind == Y_LIST;
  if (!list && src.t->kind != Y_INT) die(s->line, "for needs a list or an int");
  Var *seq = declare_var(c, " seq", src.t), *idx = declare_var(c, " idx", t_int);
  Var *it = declare_var(c, s->s, list && src.t->args.n ? src.t->args.d[0] : t_int);
  store_at(c, var_address(c, seq), src);
  store_at(c, var_address(c, idx), konst(c, t_int, 0));
  jump(c, head);
  label(c, head);
  Val i = load_at(c, var_address(c, idx), t_int);
  Val q = load_at(c, var_address(c, seq), seq->type);
  Val n = list ? load_at(c, offset(c, q, 0), t_int) : q;
  Val lt = value(c, t_bool, "slt.i64 %s, %s", i.r, n.r);
  ins(c, "brif %s, L%d(), L%d()", lt.r, body, out);
  label(c, body);
  if (list) {
    Val two[2] = {q, i};
    Val p = call_named(c, t_int, "f___at", 2, two);
    Val x = load_at(c, offset(c, p, 0), it->type);
    store_at(c, var_address(c, it), x);
  } else {
    store_at(c, var_address(c, it), i);
  }
  loop_body(c, &s->list, out, next);
  jump(c, next);
  label(c, next);
  Val j = load_at(c, var_address(c, idx), t_int);
  Val inc = value(c, t_int, "add.i64 %s, %s", j.r, konst(c, t_int, 1).r);
  store_at(c, var_address(c, idx), inc);
  jump(c, head);
  label(c, out);
  c->vars.n = mark;
}

static void switch_stmt(Ctx *c, Node *s) {
  int out = c->nlabel++, mark = c->vars.n;
  Val v = gen_expr(c, s->a, NULL);
  Var *tmp = declare_var(c, " switch", v.t);
  store_at(c, var_address(c, tmp), v);
  Node *dflt = NULL;
  for (int i = 0; i < s->list.n; i++) {
    Node *k = s->list.d[i];
    if (!k->a) {
      dflt = k;
      continue;
    }
    Node ref = {0}, eq = {0};
    ref.kind = E_NAME;
    ref.s = " switch";
    ref.line = k->line;
    eq.kind = E_BIN;
    eq.s = "==";
    eq.a = &ref;
    eq.b = k->a;
    eq.line = k->line;
    int yes = c->nlabel++, no = c->nlabel++;
    branch(c, gen_expr(c, &eq, NULL), yes, no);
    label(c, yes);
    gen_block(c, &k->list);
    jump(c, out);
    label(c, no);
  }
  if (dflt) gen_block(c, &dflt->list);
  jump(c, out);
  label(c, out);
  c->vars.n = mark;
}

/* emit `ret`, then open an unreachable block for any code that follows */
static void return_value(Ctx *c, Val v) {
  if (c->is_fiber) {
    Val a = value(c, t_int, "slotaddr 0");
    Val env = load_at(c, a, t_int);
    store_at(c, offset(c, env, 16), konst(c, t_int, 1));
  }
  if (c->is_main) {
    Val w = value(c, t_int, "trunc.i32 %s", v.r);
    ins(c, "ret %s", w.r);
  } else {
    ins(c, "ret %s", v.r);
  }
  label(c, c->nlabel++);
}

static void return_stmt(Ctx *c, Node *e, int line) {
  Val v;
  Var *keep = NULL;
  if (e && c->ret->kind != Y_VOID) {
    v = gen_expr(c, e, c->ret);
    if (c->ret->kind == Y_FUNC && v.t->kind == Y_FUNC) v.t = c->ret;
    v = convert(c, v, c->ret, line);
    if (e->kind == E_NAME) keep = lookup(c, e->s);
  } else {
    if (e) gen_expr(c, e, NULL);
    v = konst(c, t_int, 0);
  }
  destroy_from(c, 0, keep);
  return_value(c, v);
}

static void yield_stmt(Ctx *c, Node *s) {
  if (!c->is_fiber) die(s->line, "yield is only allowed directly inside a fiber body");
  int state = ++c->nstate;
  Val a = value(c, t_int, "slotaddr 0");
  Val env = load_at(c, a, t_int);
  store_at(c, offset(c, env, 8), konst(c, t_int, state));
  ins(c, "ret %s", konst(c, t_int, 0).r);
  sput(&c->body, "R%d():\n", state);
}

static void break_stmt(Ctx *c, Node *s) {
  int to = s->kind == S_BREAK ? c->brk : c->cont;
  if (to < 0) die(s->line, "break/continue outside a loop");
  destroy_from(c, c->loopmark, NULL);
  jump(c, to);
  label(c, c->nlabel++);
}

void gen_stmt(Ctx *c, Node *s) {
  switch (s->kind) {
  case S_VAR: var_stmt(c, s); break;
  case S_ASSIGN: assign_stmt(c, s); break;
  case S_SWAP: swap_stmt(c, s); break;
  case S_EXPR: gen_expr(c, s->a, NULL); break;
  case S_IF: if_stmt(c, s); break;
  case S_WHILE: while_stmt(c, s); break;
  case S_FOR: for_stmt(c, s); break;
  case S_SWITCH: switch_stmt(c, s); break;
  case S_RETURN: return_stmt(c, s->a, s->line); break;
  case S_BREAK:
  case S_CONTINUE: break_stmt(c, s); break;
  case S_YIELD: yield_stmt(c, s); break;
  case S_DEF: push(&prog->funcs, s->fn); declare_func(s->fn); break;
  case S_CLASS: break;
  }
}

/* a scoped block: its objects are destroyed when control leaves it */
void gen_block(Ctx *c, Vec *stmts) {
  int mark = c->vars.n, was_main = c->is_main;
  /* blocks at top level use stack slots, not globals */
  c->is_main = 0;
  for (int i = 0; i < stmts->n; i++) gen_stmt(c, stmts->d[i]);
  destroy_from(c, mark, NULL);
  c->vars.n = mark;
  c->is_main = was_main;
}

/* function body: the last expression is the implicit return value */
void gen_body(Ctx *c, Vec *stmts) {
  for (int i = 0; i < stmts->n; i++) {
    Node *s = stmts->d[i];
    if (i == stmts->n - 1 && s->kind == S_EXPR && c->ret->kind != Y_VOID) {
      return_stmt(c, s->a, s->line);
      return;
    }
    gen_stmt(c, s);
  }
  return_stmt(c, NULL, 0);
}
