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

