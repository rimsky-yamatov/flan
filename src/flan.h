/* flan.h - shared declarations of the Flan compiler */
#ifndef FLAN_H
#define FLAN_H
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* util */
void *xalloc(size_t n);
char *fmt(const char *f, ...);
void die(int line, const char *f, ...);
typedef struct { void **d; int n, cap; } Vec;
void push(Vec *v, void *p);
typedef struct { char *d; size_t n, cap; } Str;
void sput(Str *s, const char *f, ...);

/* lexer */
enum { T_EOF, T_NL, T_ID, T_INT, T_FLOAT, T_STR, T_PUNCT };
typedef struct { int kind, line; char *s; int len; } Tok;
Tok *lex(const char *src);

/* types */
enum { Y_VOID, Y_INT, Y_FLOAT, Y_BOOL, Y_STR, Y_NULL, Y_LIST, Y_CLASS, Y_FUNC, Y_FIBER, Y_AUTO, Y_NAME };
enum { M_VALUE, M_OWNER, M_REF, M_WREF };
typedef struct Type Type;
typedef struct Class Class;
struct Type { int kind, mode; char *name; Vec args; Class *cls; };

/* syntax tree */
enum {
  E_INT, E_FLOAT, E_STR, E_BOOL, E_NULL, E_NAME, E_THIS, E_SELF, E_ARGS, E_CAST, E_UN, E_BIN,
  E_CALL, E_MEMBER, E_TYPE, E_LAMBDA,
  S_VAR, S_ASSIGN, S_SWAP, S_EXPR, S_IF, S_WHILE, S_FOR, S_SWITCH, S_RETURN, S_BREAK,
  S_CONTINUE, S_YIELD, S_DEF, S_CLASS
};
typedef struct Node Node;
typedef struct Func Func;
struct Node {
  int kind, line;
  char *s;        /* name or operator */
  int len;        /* string literal length */
  long long i;
  double f;
  Type *type;     /* declared / cast type */
  Node *a, *b;
  Vec list;       /* arguments, statements, case values */
  Vec alt;        /* else branch, case bodies */
  Vec targs;      /* explicit template arguments */
  Func *fn;
  Class *cls;
};
typedef struct { char *name; Type *type; Node *def; } Param;
struct Func {
  char *name;
  Type *ret;
  Vec params, body, tparams;  /* Param*, Node*, Param* (template params) */
  char *borrow;               /* <name> forwarding template */
  int is_static, is_override, line, emitted;
  Class *owner;
  char *sym;                  /* IR symbol */
  Vec tenv;                   /* Bind* for instantiations */
  int vslot;
};
struct Class {
  char *name, *base_name;
  Class *base;
  Vec fields, methods, has, tparams;  /* Node*(S_VAR), Func*, Type*, Param* */
  Vec inner, tenv;
  int is_trait, laid_out, line, nslots;
  Vec layout;                         /* all fields including inherited */
  Vec vtable;                         /* Func* */
  char *vsym;
};
typedef struct { char *name; Type *type; } Bind;

/* parser */
typedef struct { Vec main; Vec funcs; Vec classes; } Program;
Program *parse(Tok *toks);
Type *mktype(int kind, const char *name);

/* code generation */
char *compile_program(Program *p, int unittest);
extern const char *flan_prelude;
extern const char *flan_runtime_ir;
#endif
