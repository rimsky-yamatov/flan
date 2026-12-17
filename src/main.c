/* main.c - the `flanc` command line driver */
#include <raicho.h>
#include "flan.h"
#ifndef _WIN32
#include <sys/stat.h>
#endif

typedef struct { const char *name; int format; const char *suffix; } Target;
static const Target targets[] = {
    {"x86_64-linux", RCH_EXE_ELF, ""},     {"aarch64-linux", RCH_EXE_ELF, ""},
    {"riscv64-linux", RCH_EXE_ELF, ""},    {"x86_64-windows", RCH_EXE_PE, ".exe"},
    {"x86_64-macos", RCH_EXE_MACHO, ""},   {"aarch64-macos", RCH_EXE_MACHO, ""},
};

static const char *host_target(void) {
#if defined(_WIN32)
  return "x86_64-windows";
#elif defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  return "aarch64-macos";
#elif defined(__APPLE__)
  return "x86_64-macos";
#elif defined(__aarch64__)
  return "aarch64-linux";
#elif defined(__riscv)
  return "riscv64-linux";
#else
  return "x86_64-linux";
#endif
}

