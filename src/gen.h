/* gen.h - internals of the code generator */
#ifndef FLAN_GEN_H
#define FLAN_GEN_H
#include "flan.h"

enum { V_SLOT, V_GLOBAL, V_ENV };
typedef struct { char *name; Type *type; int where, idx, owned; } Var;
typedef struct { char r[24]; Type *t; } Val;
typedef struct Ctx Ctx;
struct Ctx {
  Str body;
  int nreg, nlabel, nslot;
  Func *fn;
  Class *cls;
  Vec vars, tenv;
  Ctx *parent;              /* enclosing context of a lambda */
  int is_lambda, is_fiber, nenv, nstate, is_main;
  Vec captures;             /* Var* in the parent, in env order */
  Vec capfields;            /* Var* in this context */
  Type *ret;
  int brk, cont, loopmark;  /* innermost loop */
};

extern Program *prog;
extern Str module_funcs, module_data;
extern Vec func_queue, classes;

/* emission (emit.c) */
void ins(Ctx *c, const char *f, ...);
Val value(Ctx *c, Type *t, const char *f, ...);
Val konst(Ctx *c, Type *t, long long v);
void label(Ctx *c, int l);
void jump(Ctx *c, int l);
void branch(Ctx *c, Val cond, int yes, int no);
Val load_at(Ctx *c, Val addr, Type *t);
void store_at(Ctx *c, Val addr, Val v);
Val offset(Ctx *c, Val base, long long off);
Val str_lit(Ctx *c, const char *s, int len);
Val call_named(Ctx *c, Type *t, const char *nm, int n, Val *args);
void finish_func(Ctx *c, const char *sym, int nparams);

/* types (types.c) */
extern Type *t_int, *t_float, *t_bool, *t_str, *t_void, *t_null;
Type *resolve(Type *t, Vec *tenv, int line);
char *type_name(Type *t);
int same_type(Type *a, Type *b);
int convertible(Type *from, Type *to);
Val convert(Ctx *c, Val v, Type *to, int line);
Val to_string(Ctx *c, Val v, int line);
Bind *bind(const char *name, Type *t);

/* classes (class.c) */
Class *find_class(const char *name);
Class *instantiate_class(Class *c, Vec *targs, Vec *tenv, int line);
void layout_class(Class *c);
int is_subclass(Class *a, Class *b);
Var *find_field(Class *c, const char *name, int *off);
void emit_classes(void);
Val construct(Ctx *c, Class *k, Vec *args, int line);

/* calls (call.c) */
void declare_func(Func *f);
Func *select_func(Vec *cands, int n, Val *args, int want_static, Vec *targs, Vec *tenv, int line);
Val invoke(Ctx *c, Func *f, Val *self, int n, Val *args, int line);
Val gen_call(Ctx *c, Node *e);

/* expressions, statements, lambdas */
Val gen_expr(Ctx *c, Node *e, Type *want);
Val gen_address(Ctx *c, Node *e);
Var *lookup(Ctx *c, const char *name);
Var *declare_var(Ctx *c, const char *name, Type *t);
Val var_address(Ctx *c, Var *v);
void gen_stmt(Ctx *c, Node *s);
void gen_block(Ctx *c, Vec *stmts);
void gen_body(Ctx *c, Vec *stmts);
void destroy_from(Ctx *c, int mark, Var *keep);
Val gen_lambda(Ctx *c, Node *e, Type *want);
void gen_function(Func *f);
#endif
