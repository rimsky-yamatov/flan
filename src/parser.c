/* parser.c - recursive descent parser */
#include "flan.h"

typedef struct { Tok *t; int i; Program *prog; } Parser;

