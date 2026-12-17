/* lexer.c - source text to tokens */
#include <ctype.h>
#include "flan.h"

typedef struct { const char *p; int line, depth; Tok *t; int n, cap; } Lexer;

static void emit(Lexer *l, int kind, const char *s, int len) {
  if (l->n == l->cap) {
    l->cap = l->cap ? l->cap * 2 : 256;
    l->t = realloc(l->t, (size_t)l->cap * sizeof *l->t);
    if (!l->t) die(0, "out of memory");
  }
  Tok *t = &l->t[l->n++];
  t->kind = kind;
  t->line = l->line;
  t->s = xalloc((size_t)len + 1);
  memcpy(t->s, s, (size_t)len);
  t->len = len;
}

