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
