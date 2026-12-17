/* gen.h - internals of the code generator */
#ifndef FLAN_GEN_H
#define FLAN_GEN_H
#include "flan.h"

enum { V_SLOT, V_GLOBAL, V_ENV };
typedef struct { char *name; Type *type; int where, idx, owned; } Var;
typedef struct { char r[24]; Type *t; } Val;
typedef struct Ctx Ctx;
