/* lexer.c - source text to tokens */
#include <ctype.h>
#include "flan.h"

typedef struct { const char *p; int line, depth; Tok *t; int n, cap; } Lexer;

