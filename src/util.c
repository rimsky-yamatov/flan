#include "flan.h"

/* Zeroed allocation; the compiler never frees, the process is short lived. */
void *xalloc(size_t n) {
  void *p = calloc(1, n ? n : 1);
  if (!p) { fputs("flan: out of memory\n", stderr); exit(1); }
  return p;
}

/* printf into a fresh string. */
char *fmt(const char *f, ...) {
  va_list ap, bp;
  va_start(ap, f);
  va_copy(bp, ap);
  int n = vsnprintf(NULL, 0, f, ap);
  va_end(ap);
  char *s = xalloc((size_t)n + 1);
  vsnprintf(s, (size_t)n + 1, f, bp);
  va_end(bp);
  return s;
}

/* Report a compile error and stop. */
void die(int line, const char *f, ...) {
  va_list ap;
  if (line > 0) fprintf(stderr, "flan: line %d: ", line);
  else fputs("flan: ", stderr);
  va_start(ap, f);
  vfprintf(stderr, f, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}

/* Append to a growable pointer array. */
void push(Vec *v, void *p) {
  if (v->n == v->cap) {
    v->cap = v->cap ? v->cap * 2 : 8;
    v->d = realloc(v->d, (size_t)v->cap * sizeof *v->d);
    if (!v->d) die(0, "out of memory");
  }
  v->d[v->n++] = p;
}

/* printf-append to a growable string. */
void sput(Str *s, const char *f, ...) {
  va_list ap, bp;
  va_start(ap, f);
  va_copy(bp, ap);
  int n = vsnprintf(NULL, 0, f, ap);
  va_end(ap);
  if (s->n + (size_t)n + 1 > s->cap) {
    s->cap = (s->n + (size_t)n + 1) * 2;
    s->d = realloc(s->d, s->cap);
    if (!s->d) die(0, "out of memory");
  }
  vsnprintf(s->d + s->n, (size_t)n + 1, f, bp);
  va_end(bp);
  s->n += (size_t)n;
}
