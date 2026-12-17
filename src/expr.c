/* expr.c - variables and expressions */
#include "gen.h"

static int nglobals;

static Var *local(Ctx *c, const char *name) {
  for (int i = c->vars.n - 1; i >= 0; i--) {
    Var *v = c->vars.d[i];
    if (!strcmp(v->name, name)) return v;
  }
  return NULL;
}

/* a lambda copies what it uses from the surrounding code into its object */
static Var *capture(Ctx *c, const char *name) {
  for (int i = 0; i < c->capfields.n; i++) {
    Var *v = c->capfields.d[i];
    if (!strcmp(v->name, name)) return v;
  }
  Var *outer = local(c->parent, name);
  if (!outer && c->parent->is_lambda) outer = capture(c->parent, name);
  if (!outer) return NULL;
  Var *v = xalloc(sizeof *v);
  *v = *outer;
  v->where = V_ENV;
  v->idx = c->nenv++;
  v->owned = 0;
  push(&c->captures, outer);
  push(&c->capfields, v);
  return v;
}

/* top-level variables are globals, visible to every function */
static Vec globals;

Var *lookup(Ctx *c, const char *name) {
  Var *v = local(c, name);
  if (v) return v;
  if (c->is_lambda) {
    v = capture(c, name);
    if (v) return v;
  }
  if (!c->is_main)
    for (int i = globals.n - 1; i >= 0; i--) {
      v = globals.d[i];
      if (!strcmp(v->name, name)) return v;
    }
  return NULL;
}

/* locals of a fiber live in its object so they survive `yield` */
Var *declare_var(Ctx *c, const char *name, Type *t) {
  Var *v = xalloc(sizeof *v);
  v->name = fmt("%s", name);
  v->type = t;
  if (c->is_main) {
    v->where = V_GLOBAL;
    v->idx = nglobals++;
    sput(&module_data, "global @g%d: [8 x i8] align=8\n", v->idx);
    push(&globals, v);
  } else if (c->is_fiber) {
    v->where = V_ENV;
    v->idx = c->nenv++;
  } else {
    v->where = V_SLOT;
    v->idx = c->nslot++;
  }
  push(&c->vars, v);
  return v;
}

Val var_address(Ctx *c, Var *v) {
  if (v->where == V_SLOT) return value(c, t_int, "slotaddr %d", v->idx);
  if (v->where == V_GLOBAL) return value(c, t_int, "globaladdr @g%d", v->idx);
  Val a = value(c, t_int, "slotaddr 0");
  Val env = load_at(c, a, t_int);
  return offset(c, env, 24 + 8 * v->idx);
}

static Val field_address(Ctx *c, Val obj, const char *nm, int line) {
  int off;
  if (obj.t->kind != Y_CLASS) die(line, "%s has no member '%s'", type_name(obj.t), nm);
  Var *f = find_field(obj.t->cls, nm, &off);
  if (!f) die(line, "%s has no member '%s'", obj.t->cls->name, nm);
  Val p = offset(c, obj, off);
  p.t = f->type;
  return p;
}

/* address of an assignable expression; `.t` is the type stored there */
Val gen_address(Ctx *c, Node *e) {
  if (e->kind == E_NAME) {
    Var *v = lookup(c, e->s);
    if (v) {
      Val a = var_address(c, v);
      a.t = v->type;
      return a;
    }
    Var *self = lookup(c, "$this");
    if (self) return field_address(c, load_at(c, var_address(c, self), self->type), e->s, e->line);
    die(e->line, "unknown variable '%s'", e->s);
  }
  if (e->kind == E_MEMBER) return field_address(c, gen_expr(c, e->a, NULL), e->s, e->line);
  die(e->line, "expression is not assignable");
  return (Val){"", t_void};
}

/* weak references read as null once the object was destroyed */
static Val check_weak(Ctx *c, Val v) {
  if (v.t->kind != Y_CLASS || v.t->mode != M_WREF) return v;
  int live = c->nlabel++, check = c->nlabel++, out = c->nlabel++;
  Val slot = value(c, t_int, "slotaddr %d", c->nslot++);
  store_at(c, slot, konst(c, t_int, 0));
  branch(c, v, check, out);
  label(c, check);
  branch(c, load_at(c, offset(c, v, 8), t_bool), live, out);
  label(c, live);
  store_at(c, slot, v);
  jump(c, out);
  label(c, out);
  return load_at(c, slot, v.t);
}

static Val logical(Ctx *c, Node *e) {
  int rhs = c->nlabel++, out = c->nlabel++;
  Val slot = value(c, t_int, "slotaddr %d", c->nslot++);
  Val a = convert(c, gen_expr(c, e->a, t_bool), t_bool, e->line);
  store_at(c, slot, a);
  if (e->s[0] == '&') branch(c, a, rhs, out);
  else branch(c, a, out, rhs);
  label(c, rhs);
  store_at(c, slot, convert(c, gen_expr(c, e->b, t_bool), t_bool, e->line));
  jump(c, out);
  label(c, out);
  return load_at(c, slot, t_bool);
}

static Val compare(Ctx *c, const char *ir, Val a, Val b) {
  Val r = value(c, t_bool, "%s.i64 %s, %s", ir, a.r, b.r);
  return value(c, t_bool, "zext.i64 %s", r.r);
}

static Val float_op(Ctx *c, const char *op, Val a, Val b, int line) {
  Val x = value(c, t_float, "bitcast.f64 %s", a.r), y = value(c, t_float, "bitcast.f64 %s", b.r);
  const char *arith = !strcmp(op, "+") ? "fadd" : !strcmp(op, "-") ? "fsub" : !strcmp(op, "*") ? "fmul"
                      : !strcmp(op, "/") ? "fdiv" : NULL;
  if (arith) {
    Val r = value(c, t_float, "%s.f64 %s, %s", arith, x.r, y.r);
    return value(c, t_float, "bitcast.i64 %s", r.r);
  }
  if (op[0] == '>') {
    Val t = x;
    x = y;
    y = t;
  }
  const char *cmp = op[0] == '=' || op[0] == '!' ? "fcmp.eq" : op[1] == '=' ? "fcmp.le" : "fcmp.lt";
  if (!strchr("<>=!", op[0])) die(line, "operator %s is not defined for float", op);
  Val r = value(c, t_bool, "%s.f64 %s, %s", cmp, x.r, y.r);
  Val z = value(c, t_bool, "zext.i64 %s", r.r);
  if (op[0] == '!') z = value(c, t_bool, "xor.i64 %s, %s", z.r, konst(c, t_int, 1).r);
  return z;
}

static Val int_op(Ctx *c, const char *op, Val a, Val b, int line) {
  static const char *tab[][2] = {{"+", "add"}, {"-", "sub"}, {"*", "mul"}, {"/", "sdiv"}, {"%", "srem"}};
  for (int i = 0; i < 5; i++)
    if (!strcmp(op, tab[i][0])) return value(c, t_int, "%s.i64 %s, %s", tab[i][1], a.r, b.r);
  if (!strcmp(op, "==")) return compare(c, "eq", a, b);
  if (!strcmp(op, "!=")) return compare(c, "ne", a, b);
  if (!strcmp(op, "<")) return compare(c, "slt", a, b);
  if (!strcmp(op, "<=")) return compare(c, "sle", a, b);
  if (!strcmp(op, ">")) return compare(c, "slt", b, a);
  if (!strcmp(op, ">=")) return compare(c, "sle", b, a);
  die(line, "unsupported operator %s", op);
  return a;
}

static Val binary_values(Ctx *c, const char *op, Val a, Val b, int line) {
  if (!strcmp(op, ":==")) return compare(c, "eq", a, b);
  if (!strcmp(op, ":!=")) return compare(c, "ne", a, b);
  if (a.t->kind == Y_STR || b.t->kind == Y_STR) {
    Val two[2] = {to_string(c, a, line), to_string(c, b, line)};
    if (!strcmp(op, "+")) return call_named(c, t_str, "f___cat", 2, two);
    if (a.t->kind != b.t->kind) die(line, "cannot compare string with another type");
    if (!strcmp(op, "==")) return call_named(c, t_bool, "f___streq", 2, two);
    if (!strcmp(op, "!=")) {
      Val r = call_named(c, t_bool, "f___streq", 2, two);
      return value(c, t_bool, "xor.i64 %s, %s", r.r, konst(c, t_int, 1).r);
    }
    die(line, "operator %s is not defined for strings", op);
  }
  if (a.t->kind == Y_FLOAT || b.t->kind == Y_FLOAT)
    return float_op(c, op, convert(c, a, t_float, line), convert(c, b, t_float, line), line);
  if (a.t->kind != b.t->kind && a.t->kind != Y_NULL && b.t->kind != Y_NULL)
    die(line, "type mismatch: %s %s %s", type_name(a.t), op, type_name(b.t));
  return int_op(c, op, a, b, line);
}

static Val binary(Ctx *c, Node *e) {
  if (!strcmp(e->s, "&&") || !strcmp(e->s, "||")) return logical(c, e);
  Val a = gen_expr(c, e->a, NULL);
  Val b = gen_expr(c, e->b, NULL);
  return binary_values(c, e->s, a, b, e->line);
}

static Val unary(Ctx *c, Node *e) {
  Val a = gen_expr(c, e->a, NULL);
  if (e->s[0] == '!') return value(c, t_bool, "xor.i64 %s, %s", a.r, konst(c, t_int, 1).r);
  if (a.t->kind == Y_FLOAT) {
    Val x = value(c, t_float, "bitcast.f64 %s", a.r);
    Val n = value(c, t_float, "fneg.f64 %s", x.r);
    return value(c, t_float, "bitcast.i64 %s", n.r);
  }
  return value(c, t_int, "sub.i64 %s, %s", konst(c, t_int, 0).r, a.r);
}

/* explicit casts `[type]expr` */
static Val cast(Ctx *c, Node *e) {
  Type *t = resolve(e->type, &c->tenv, e->line);
  Val v = gen_expr(c, e->a, t);
  if (t->kind == Y_STR) return to_string(c, v, e->line);
  if (t->kind == Y_INT && v.t->kind == Y_FLOAT) {
    Val x = value(c, t_float, "bitcast.f64 %s", v.r);
    return value(c, t_int, "fptosi.i64 %s", x.r);
  }
  if (t->kind == Y_INT && v.t->kind == Y_BOOL) {
    v.t = t_int;
    return v;
  }
  return convert(c, v, t, e->line);
}

static Val name_value(Ctx *c, Node *e) {
  Val a = gen_address(c, e);
  return check_weak(c, load_at(c, a, a.t));
}

/* `want` is a hint used by lambdas that become fibers */
Val gen_expr(Ctx *c, Node *e, Type *want) {
  switch (e->kind) {
  case E_INT: return konst(c, t_int, e->i);
  case E_BOOL: return konst(c, t_bool, e->i);
  case E_NULL: return konst(c, t_null, 0);
  case E_STR: return str_lit(c, e->s, e->len);
  case E_FLOAT: {
    long long bits;
    memcpy(&bits, &e->f, 8);
    return konst(c, t_float, bits);
  }
  case E_NAME:
  case E_MEMBER: return name_value(c, e);
  case E_THIS: {
    Var *v = lookup(c, "$this");
    if (!v) die(e->line, "$this outside a method");
    return load_at(c, var_address(c, v), v->type);
  }
  case E_CAST: return cast(c, e);
  case E_UN: return unary(c, e);
  case E_BIN: return binary(c, e);
  case E_CALL: return gen_call(c, e);
  case E_LAMBDA: return gen_lambda(c, e, want);
  default: die(e->line, "expression not allowed here"); return konst(c, t_void, 0);
  }
}
