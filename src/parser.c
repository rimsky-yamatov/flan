/* parser.c - recursive descent parser */
#include "flan.h"

typedef struct { Tok *t; int i; Program *prog; } Parser;

static Node *expr(Parser *p);
static Node *postfix(Parser *p);
static Node *statement(Parser *p);
static Type *type(Parser *p);
static Class *class_decl(Parser *p, int is_trait);
static Func *func_decl(Parser *p, Class *owner);

/* token helpers */
static Tok *cur(Parser *p) { return &p->t[p->i]; }

static int is(Parser *p, const char *s) {
  Tok *t = cur(p);
  return (t->kind == T_PUNCT || t->kind == T_ID) && !strcmp(t->s, s);
}

static int eat(Parser *p, const char *s) {
  if (!is(p, s)) return 0;
  p->i++;
  return 1;
}

static void want(Parser *p, const char *s) {
  if (!eat(p, s)) die(cur(p)->line, "expected '%s' near '%s'", s, cur(p)->kind == T_NL ? "end of line" : cur(p)->s);
}

static char *name(Parser *p) {
  if (cur(p)->kind != T_ID) die(cur(p)->line, "expected a name near '%s'", cur(p)->s);
  return p->t[p->i++].s;
}

static void skip_nl(Parser *p) { while (cur(p)->kind == T_NL) p->i++; }

static Node *node(Parser *p, int kind) {
  Node *n = xalloc(sizeof *n);
  n->kind = kind;
  n->line = cur(p)->line;
  return n;
}

/* types */
Type *mktype(int kind, const char *nm) {
  Type *t = xalloc(sizeof *t);
  t->kind = kind;
  t->name = nm ? fmt("%s", nm) : NULL;
  return t;
}

static void type_args(Parser *p, Vec *out) {
  do push(out, type(p));
  while (eat(p, ","));
  want(p, ">");
}

/* a type as written inside [ ] or < >; returns NULL if this is not one */
static Type *type(Parser *p) {
  int mode = M_VALUE;
  if (eat(p, "owner")) mode = M_OWNER;
  else if (eat(p, "ref")) mode = M_REF;
  else if (eat(p, "wref")) mode = M_WREF;
  if (mode != M_VALUE) want(p, ":");
  if (cur(p)->kind != T_ID) return NULL;
  char *n = name(p);
  Type *t;
  if (!strcmp(n, "int")) t = mktype(Y_INT, n);
  else if (!strcmp(n, "float")) t = mktype(Y_FLOAT, n);
  else if (!strcmp(n, "bool")) t = mktype(Y_BOOL, n);
  else if (!strcmp(n, "string") || !strcmp(n, "stringliteral")) t = mktype(Y_STR, n);
  else if (!strcmp(n, "void")) t = mktype(Y_VOID, n);
  else if (!strcmp(n, "auto")) t = mktype(Y_AUTO, n);
  else if (!strcmp(n, "fiber")) t = mktype(Y_FIBER, n);
  else if (!strcmp(n, "list")) t = mktype(Y_LIST, n);
  else if (!strncmp(n, "func", 4) && strstr(n, "_obj")) t = mktype(Y_FUNC, n);
  else t = mktype(Y_NAME, n);
  t->mode = mode;
  if (eat(p, "<")) type_args(p, &t->args);
  return t;
}

static Type *bracket_type(Parser *p) {
  want(p, "[");
  Type *t = type(p);
  if (!t) die(cur(p)->line, "expected a type");
  want(p, "]");
  return t;
}

/* `:(a, b)` */
static void call_args(Parser *p, Vec *out) {
  want(p, ":");
  want(p, "(");
  if (eat(p, ")")) return;
  do push(out, expr(p));
  while (eat(p, ","));
  want(p, ")");
}

/* try to read `<types>` followed by `:(` ; rewinds on failure */
static int template_args(Parser *p, Vec *out) {
  int save = p->i;
  if (!eat(p, "<")) return 0;
  for (;;) {
    int k = cur(p)->kind;
    if (k != T_ID) break;
    Type *t = type(p);
    if (!t) break;
    push(out, t);
    if (eat(p, ",")) continue;
    if (eat(p, ">") && is(p, ":")) return 1;
    break;
  }
  p->i = save;
  out->n = 0;
  return 0;
}

/* block of statements up to one of the terminators */
static void block(Parser *p, Vec *out) {
  for (;;) {
    skip_nl(p);
    if (is(p, "end") || is(p, "elif") || is(p, "else") || is(p, "case") || is(p, "default")) return;
    if (cur(p)->kind == T_EOF) die(cur(p)->line, "missing 'end'");
    push(out, statement(p));
  }
}

/* `def:[ret](params) body end` used as a value */
static Node *lambda(Parser *p) {
  Node *n = node(p, E_LAMBDA);
  Func *f = xalloc(sizeof *f);
  f->line = n->line;
  want(p, "def");
  want(p, ":");
  if (is(p, "[")) f->ret = bracket_type(p);
  else f->ret = mktype(Y_VOID, "void");
  want(p, "(");
  if (!eat(p, ")")) {
    do {
      Param *a = xalloc(sizeof *a);
      a->type = bracket_type(p);
      a->name = cur(p)->kind == T_ID ? name(p) : fmt("$arg%d", f->params.n);
      push(&f->params, a);
    } while (eat(p, ","));
    want(p, ")");
  }
  block(p, &f->body);
  want(p, "end");
  n->fn = f;
  return n;
}

/* literals, names, casts and parenthesised expressions */
static Node *primary(Parser *p) {
  Tok *t = cur(p);
  Node *n;
  if (t->kind == T_INT) {
    n = node(p, E_INT);
    n->i = strtoll(t->s, NULL, 10);
    p->i++;
  } else if (t->kind == T_FLOAT) {
    n = node(p, E_FLOAT);
    n->f = strtod(t->s, NULL);
    p->i++;
  } else if (t->kind == T_STR) {
    n = node(p, E_STR);
    n->s = t->s;
    n->len = t->len;
    p->i++;
  } else if (is(p, "true") || is(p, "false")) {
    n = node(p, E_BOOL);
    n->i = is(p, "true");
    p->i++;
  } else if (eat(p, "null")) {
    n = node(p, E_NULL);
  } else if (is(p, "def")) {
    n = lambda(p);
  } else if (eat(p, "(")) {
    n = expr(p);
    want(p, ")");
  } else if (is(p, "[")) {
    int line = t->line;
    Type *ty = bracket_type(p);
    if (ty->kind == Y_NAME && !strcmp(ty->name, "self")) {
      n = node(p, E_SELF);
    } else if (is(p, ".")) {
      n = node(p, E_TYPE);
      n->type = ty;
    } else {
      n = node(p, E_CAST);
      n->type = ty;
      n->a = postfix(p);
    }
    n->line = line;
  } else if (t->kind == T_ID) {
    n = node(p, E_NAME);
    n->s = name(p);
    if (!strcmp(n->s, "$this")) n->kind = E_THIS;
    if (!strcmp(n->s, "$args")) n->kind = E_ARGS;
    if (n->s[0] == '@') {
      /* `[string]@typeinfo:()` : call on the current type */
      Node *self = node(p, E_SELF), *m = node(p, E_MEMBER);
      m->a = self;
      m->s = n->s;
      n = m;
    }
  } else {
    die(t->line, "unexpected '%s'", t->kind == T_NL ? "end of line" : t->s);
    return NULL;
  }
  return n;
}

/* member access and calls */
static Node *postfix(Parser *p) {
  Node *n = primary(p);
  for (;;) {
    Vec targs = {0};
    if (eat(p, ".")) {
      Node *m = node(p, E_MEMBER);
      m->a = n;
      m->s = name(p);
      n = m;
    } else if ((n->kind == E_NAME || n->kind == E_MEMBER) && template_args(p, &targs)) {
      Node *c = node(p, E_CALL);
      c->a = n;
      c->targs = targs;
      call_args(p, &c->list);
      n = c;
    } else if (is(p, ":") && !strcmp(p->t[p->i + 1].s, "(")) {
      Node *c = node(p, E_CALL);
      c->a = n;
      call_args(p, &c->list);
      n = c;
    } else {
      return n;
    }
  }
}

static Node *unary(Parser *p) {
  if (is(p, "-") || is(p, "!") || is(p, "not")) {
    Node *n = node(p, E_UN);
    n->s = fmt("%s", is(p, "-") ? "-" : "!");
    p->i++;
    n->a = unary(p);
    return n;
  }
  return postfix(p);
}

static int precedence(Parser *p) {
  static const struct { const char *op; int prec; } tab[] = {
      {"||", 1}, {"or", 1}, {"&&", 2}, {"and", 2}, {"==", 3}, {"!=", 3}, {":==", 3}, {":!=", 3},
      {"<", 4}, {">", 4}, {"<=", 4}, {">=", 4}, {"+", 5}, {"-", 5}, {"*", 6}, {"/", 6}, {"%", 6}};
  if (cur(p)->kind != T_PUNCT && cur(p)->kind != T_ID) return 0;
  for (size_t i = 0; i < sizeof tab / sizeof *tab; i++)
    if (is(p, tab[i].op)) return tab[i].prec;
  return 0;
}

/* precedence climbing */
static Node *binary(Parser *p, int min) {
  Node *lhs = unary(p);
  for (;;) {
    int prec = precedence(p);
    if (prec < min || !prec) return lhs;
    Node *n = node(p, E_BIN);
    n->s = p->t[p->i++].s;
    if (!strcmp(n->s, "and")) n->s = "&&";
    if (!strcmp(n->s, "or")) n->s = "||";
    n->a = lhs;
    n->b = binary(p, prec + 1);
    lhs = n;
  }
}

static Node *expr(Parser *p) { return binary(p, 1); }

/* `[type]: name <- init` */
static Node *var_decl(Parser *p) {
  Node *n = node(p, S_VAR);
  n->type = bracket_type(p);
  want(p, ":");
  n->s = name(p);
  if (eat(p, "<-")) n->a = expr(p);
  return n;
}

static Node *if_stmt(Parser *p) {
  Node *n = node(p, S_IF);
  n->a = expr(p);
  block(p, &n->list);
  if (eat(p, "elif")) {
    push(&n->alt, if_stmt(p));
    return n;
  }
  if (eat(p, "else")) block(p, &n->alt);
  want(p, "end");
  return n;
}

/* switch with `case v: ...` and `default: ...`; no fallthrough */
static Node *switch_stmt(Parser *p) {
  Node *n = node(p, S_SWITCH);
  n->a = expr(p);
  skip_nl(p);
  while (is(p, "case") || is(p, "default")) {
    Node *c = node(p, S_IF);
    if (eat(p, "case")) c->a = expr(p);
    else p->i++;
    want(p, ":");
    block(p, &c->list);
    push(&n->list, c);
  }
  want(p, "end");
  return n;
}

/* declarations, control flow, assignments and expression statements */
static Node *statement(Parser *p) {
  Node *n;
  if (is(p, "[")) {
    /* a declaration is `[T]:` followed by a name */
    int save = p->i;
    bracket_type(p);
    int decl = is(p, ":") && p->t[p->i + 1].kind == T_ID;
    p->i = save;
    if (decl) return var_decl(p);
  }
  if (eat(p, "if")) return if_stmt(p);
  if (eat(p, "while")) {
    n = node(p, S_WHILE);
    n->a = expr(p);
    block(p, &n->list);
    want(p, "end");
    return n;
  }
  if (eat(p, "for")) {
    n = node(p, S_FOR);
    n->s = name(p);
    want(p, "in");
    n->a = expr(p);
    block(p, &n->list);
    want(p, "end");
    return n;
  }
  if (eat(p, "switch")) return switch_stmt(p);
  if (is(p, "def") && p->t[p->i + 1].kind == T_ID) {
    n = node(p, S_DEF);
    n->fn = func_decl(p, NULL);
    return n;
  }
  if (eat(p, "class")) {
    n = node(p, S_CLASS);
    n->cls = class_decl(p, 0);
    return n;
  }
  if (eat(p, "trait")) {
    n = node(p, S_CLASS);
    n->cls = class_decl(p, 1);
    return n;
  }
  if (eat(p, "return")) {
    n = node(p, S_RETURN);
    if (cur(p)->kind != T_NL && !is(p, "end")) n->a = expr(p);
    return n;
  }
  if (is(p, "break") || is(p, "continue") || is(p, "yield")) {
    n = node(p, is(p, "break") ? S_BREAK : is(p, "continue") ? S_CONTINUE : S_YIELD);
    p->i++;
    return n;
  }
  n = node(p, S_EXPR);
  n->a = expr(p);
  if (is(p, "<=>") || is(p, ":<=>")) {
    n->kind = S_SWAP;
    n->s = p->t[p->i++].s;
    n->b = expr(p);
  } else if (is(p, "=") || is(p, "<-") || is(p, ":=") || is(p, "+=") || is(p, "-=") || is(p, "*=") || is(p, "/=") || is(p, "%=")) {
    n->kind = S_ASSIGN;
    n->s = p->t[p->i++].s;
    n->b = expr(p);
  }
  return n;
}

/* `<T, U=bool>` after a function or class name */
static void template_params(Parser *p, Vec *out) {
  do {
    Param *a = xalloc(sizeof *a);
    a->name = name(p);
    if (eat(p, "=")) a->type = type(p);
    push(out, a);
  } while (eat(p, ","));
  want(p, ">");
}

static void func_params(Parser *p, Func *f) {
  want(p, "(");
  if (eat(p, ")")) return;
  if (eat(p, "<")) {
    f->borrow = name(p);
    want(p, ">");
    want(p, ")");
    return;
  }
  do {
    Param *a = xalloc(sizeof *a);
    a->type = bracket_type(p);
    /* the name may be omitted: it becomes $argN */
    a->name = cur(p)->kind == T_ID ? name(p) : fmt("$arg%d", f->params.n);
    if (eat(p, "=")) a->def = expr(p);
    push(&f->params, a);
  } while (eat(p, ","));
  want(p, ")");
}

/* `def name<T>:[ret](params) |attr| body end` */
static Func *func_decl(Parser *p, Class *owner) {
  Func *f = xalloc(sizeof *f);
  f->line = cur(p)->line;
  f->owner = owner;
  want(p, "def");
  f->name = name(p);
  if (eat(p, "<")) template_params(p, &f->tparams);
  want(p, ":");
  if (is(p, "[")) f->ret = bracket_type(p);
  else f->ret = mktype(Y_VOID, "void");
  func_params(p, f);
  while (eat(p, "|")) {
    char *a = name(p);
    if (!strcmp(a, "static")) f->is_static = 1;
    else if (!strcmp(a, "override")) f->is_override = 1;
    else die(f->line, "unknown attribute |%s|", a);
    want(p, "|");
  }
  if (owner && !strcmp(f->name, "@unittest")) f->is_static = 1;
  block(p, &f->body);
  want(p, "end");
  return f;
}

/* one declaration inside a class or trait body */
static void member(Parser *p, Class *c) {
  if (is(p, "def")) {
    push(&c->methods, func_decl(p, c));
  } else if (eat(p, "class")) {
    push(&c->inner, class_decl(p, 0));
  } else if (eat(p, "has")) {
    Type *t = type(p);
    if (!t) die(cur(p)->line, "expected a trait name");
    push(&c->has, t);
  } else if (is(p, "[")) {
    push(&c->fields, var_decl(p));
  } else {
    die(cur(p)->line, "unexpected '%s' in class body", cur(p)->s);
  }
}

static Class *class_decl(Parser *p, int is_trait) {
  Class *c = xalloc(sizeof *c);
  c->line = cur(p)->line;
  c->is_trait = is_trait;
  c->name = name(p);
  if (eat(p, "<")) template_params(p, &c->tparams);
  if (eat(p, ":")) {
    want(p, "[");
    c->base_name = name(p);
    want(p, "]");
  }
  for (;;) {
    skip_nl(p);
    if (eat(p, "end")) break;
    member(p, c);
  }
  push(&p->prog->classes, c);
  return c;
}

/* a whole source file: top-level statements form the body of main */
Program *parse(Tok *toks) {
  Parser p = {0};
  p.t = toks;
  p.prog = xalloc(sizeof *p.prog);
  for (;;) {
    skip_nl(&p);
    if (cur(&p)->kind == T_EOF) return p.prog;
    Node *s = statement(&p);
    if (s->kind == S_DEF) push(&p.prog->funcs, s->fn);
    else if (s->kind != S_CLASS) push(&p.prog->main, s);
  }
}
