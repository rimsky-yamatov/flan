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
