/* emit.c - writing Raicho textual IR. Every Flan value is an i64. */
#include "gen.h"

Str module_funcs, module_data;
static int nstrings;

/* one instruction without a result */
void ins(Ctx *c, const char *f, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  sput(&c->body, "  %s\n", buf);
}

/* one instruction that defines a new register */
Val value(Ctx *c, Type *t, const char *f, ...) {
  char buf[512];
  Val v;
  va_list ap;
  va_start(ap, f);
  vsnprintf(buf, sizeof buf, f, ap);
  va_end(ap);
  snprintf(v.r, sizeof v.r, "%%v%d", c->nreg++);
  v.t = t;
  sput(&c->body, "  %s = %s\n", v.r, buf);
  return v;
}

Val konst(Ctx *c, Type *t, long long n) { return value(c, t, "iconst.i64 %lld", n); }

void label(Ctx *c, int l) { sput(&c->body, "L%d():\n", l); }

void jump(Ctx *c, int l) { ins(c, "br L%d()", l); }

void branch(Ctx *c, Val cond, int yes, int no) {
  Val b = value(c, t_bool, "ne.i64 %s, 0", cond.r);
  ins(c, "brif %s, L%d(), L%d()", b.r, yes, no);
}

Val load_at(Ctx *c, Val addr, Type *t) { return value(c, t, "load.i64 %s", addr.r); }

void store_at(Ctx *c, Val addr, Val v) { ins(c, "store.i64 %s, %s", addr.r, v.r); }

/* address `base + off`, where base is an integer value */
Val offset(Ctx *c, Val base, long long off) {
  Val p = value(c, t_int, "inttoptr.ptr %s", base.r);
  if (!off) return p;
  Val o = konst(c, t_int, off);
  return value(c, t_int, "ptradd %s, %s", p.r, o.r);
}

/* string constants are [i64 length][bytes] in read-only data */
Val str_lit(Ctx *c, const char *s, int len) {
  int id = nstrings++;
  sput(&module_data, "global @s%d: [%d x i8] const align=8 = bytes(\"", id, len + 8);
  for (int i = 0; i < 8; i++) sput(&module_data, "%02x", (unsigned)(((uint64_t)len >> (8 * i)) & 255));
  for (int i = 0; i < len; i++) sput(&module_data, "%02x", (unsigned char)s[i]);
  sput(&module_data, "\")\n");
  Val p = value(c, t_int, "globaladdr @s%d", id);
  return value(c, t_str, "ptrtoint.i64 %s", p.r);
}

/* direct call; all arguments and the result are i64 */
Val call_named(Ctx *c, Type *t, const char *nm, int n, Val *args) {
  Str a = {0};
  sput(&a, "%s", "");
  for (int i = 0; i < n; i++) sput(&a, "%s%s", i ? ", " : "", args[i].r);
  return value(c, t, "call @%s(%s)", nm, a.d);
}

/* wrap the collected body in a function definition */
void finish_func(Ctx *c, const char *sym, int nparams) {
  int is_main = !strcmp(sym, "main");
  sput(&module_funcs, "func @%s(", sym);
  for (int i = 0; i < nparams; i++) sput(&module_funcs, "%si64", i ? ", " : "");
  sput(&module_funcs, ") -> %s cc=c {\nentry(", is_main ? "i32" : "i64");
  for (int i = 0; i < nparams; i++) sput(&module_funcs, "%s%%p%d: i64", i ? ", " : "", i);
  sput(&module_funcs, "):\n");
  for (int i = 0; i < c->nslot; i++) sput(&module_funcs, "  slot %d: size=8 align=8\n", i);
  sput(&module_funcs, "%s}\n", c->body.d ? c->body.d : "");
}
