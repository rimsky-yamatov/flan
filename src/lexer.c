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

/* `#- ... -#` comments nest; the number of dashes does not matter. */
static void block_comment(Lexer *l) {
  int depth = 0;
  do {
    if (l->p[0] == '#' && l->p[1] == '-') {
      depth++;
      l->p += 2;
      while (*l->p == '-' && l->p[1] != '#') l->p++;
    } else if (l->p[0] == '-' && l->p[1] == '#') {
      depth--;
      l->p += 2;
    } else {
      if (!*l->p) die(l->line, "unterminated comment");
      if (*l->p == '\n') l->line++;
      l->p++;
    }
  } while (depth > 0);
}

static void string_lit(Lexer *l) {
  char q = *l->p++;
  Str s = {0};
  int n = 0;
  sput(&s, "%s", "");
  while (*l->p && *l->p != q) {
    char c = *l->p++;
    if (c == '\n') die(l->line, "newline in string literal");
    if (c == '\\' && *l->p) {
      c = *l->p++;
      if (c == 'n') c = '\n';
      else if (c == 't') c = '\t';
      else if (c == 'r') c = '\r';
      else if (c == '0') c = 0;
    }
    sput(&s, "%c", c);
    n++;
  }
  if (*l->p != q) die(l->line, "unterminated string literal");
  l->p++;
  emit(l, T_STR, s.d, n);
}

static void number(Lexer *l) {
  const char *b = l->p;
  int kind = T_INT;
  while (isdigit((unsigned char)*l->p)) l->p++;
  if (*l->p == '.' && isdigit((unsigned char)l->p[1])) {
    kind = T_FLOAT;
    l->p++;
    while (isdigit((unsigned char)*l->p)) l->p++;
  }
  emit(l, kind, b, (int)(l->p - b));
}

/* identifiers may start with `$` ($this, $args) or `@` (@init, @new) */
static void identifier(Lexer *l) {
  const char *b = l->p++;
  while (isalnum((unsigned char)*l->p) || *l->p == '_' || (unsigned char)*l->p >= 0x80) l->p++;
  emit(l, T_ID, b, (int)(l->p - b));
}

static void punct(Lexer *l) {
  static const char *ops[] = {":<=>", "<=>", ":==", ":!=", ":=", "<-", "==", "!=", "<=", ">=",
                              "+=", "-=", "*=", "/=", "%=", "&&", "||", NULL};
  for (int i = 0; ops[i]; i++) {
    size_t n = strlen(ops[i]);
    if (!strncmp(l->p, ops[i], n)) {
      emit(l, T_PUNCT, l->p, (int)n);
      l->p += n;
      return;
    }
  }
  if (!strchr("()[]<>+-*/%=!.,:;|", *l->p)) die(l->line, "unexpected character '%c'", *l->p);
  if (*l->p == '(' || *l->p == '[') l->depth++;
  if ((*l->p == ')' || *l->p == ']') && l->depth) l->depth--;
  emit(l, *l->p == ';' ? T_NL : T_PUNCT, l->p, 1);
  l->p++;
}

/* Newlines end statements except inside parentheses or brackets. */
Tok *lex(const char *src) {
  Lexer l = {0};
  l.p = src;
  l.line = 1;
  while (*l.p) {
    unsigned char c = (unsigned char)*l.p;
    if (c == '\n') {
      if (!l.depth) emit(&l, T_NL, "\n", 1);
      l.line++;
      l.p++;
    } else if (isspace(c)) {
      l.p++;
    } else if (c == '#' && l.p[1] == '-') {
      block_comment(&l);
    } else if (c == '#') {
      while (*l.p && *l.p != '\n') l.p++;
    } else if (c == '\'' || c == '"') {
      string_lit(&l);
    } else if (isdigit(c)) {
      number(&l);
    } else if (isalpha(c) || c == '_' || c == '$' || c == '@' || c >= 0x80) {
      identifier(&l);
    } else {
      punct(&l);
    }
  }
  emit(&l, T_NL, "\n", 1);
  emit(&l, T_EOF, "", 0);
  return l.t;
}
