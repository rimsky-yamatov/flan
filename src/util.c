#include "flan.h"

/* Zeroed allocation; the compiler never frees, the process is short lived. */
void *xalloc(size_t n) {
  void *p = calloc(1, n ? n : 1);
  if (!p) { fputs("flan: out of memory\n", stderr); exit(1); }
  return p;
}

