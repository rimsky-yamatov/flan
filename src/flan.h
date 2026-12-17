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
