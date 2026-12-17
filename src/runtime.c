/* runtime.c - the parts of a compiled program that are not user code.
 * The heap is a static arena; the rest of the runtime is written in Flan. */
#include "flan.h"

const char *flan_runtime_ir =
    "func @rt_write(i64, ptr, i64) -> i64 cc=c link=extern_decl\n"
    "func @rt_exit(i64) -> i64 cc=c link=extern_decl\n"
    "global @flan_heap: [134217728 x i8] align=16\n"
    "global @flan_hp: [8 x i8] align=8\n"
    "func @rt_alloc(i64) -> i64 cc=c {\n"
    "entry(%n: i64):\n"
    "  %a = add.i64 %n, 15\n"
    "  %s = and.i64 %a, -16\n"
    "  %hp = globaladdr @flan_hp\n"
    "  %used = load.i64 %hp\n"
    "  %next = add.i64 %used, %s\n"
    "  %over = ult.i64 134217728, %next\n"
    "  brif %over, oom(), ok()\n"
    "oom():\n"
    "  %x = call @rt_exit(3)\n"
    "  trap 3\n"
    "ok():\n"
    "  store.i64 %hp, %next\n"
    "  %base = globaladdr @flan_heap\n"
    "  %p = ptradd %base, %used\n"
    "  %r = ptrtoint.i64 %p\n"
    "  ret %r\n"
    "}\n";

/* A string is a pointer to [length, bytes]; a list is [length, capacity, data]. */
const char *flan_prelude =
    "def __strnew:[int]([int]n)\n"
    "  [int]: s <- __alloc:(n + 8)\n"
    "  __poke:(s, n)\n"
    "  s\n"
    "end\n"
    "def __copy:([int]d, [int]s, [int]n)\n"
    "  [int]: i\n"
    "  while i < n\n"
    "    __pokeb:(d + i, __peekb:(s + i))\n"
    "    i += 1\n"
    "  end\n"
    "end\n"
