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

