/* func.c - functions, lambdas, fibers and the module as a whole */
#include "gen.h"

Program *prog;
Vec func_queue;
static int nlambdas;

