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

static void usage(void) {
  fputs("usage: flanc [options] file.flan\n"
        "  -o FILE          output file\n"
        "  --target NAME    x86_64-linux aarch64-linux riscv64-linux\n"
        "                   x86_64-windows x86_64-macos aarch64-macos\n"
        "  -O0 | -O         disable / enable optimisation (default: -O)\n"
        "  --emit-ir        write Raicho textual IR instead of an executable\n"
        "  --unittest       call every @unittest before the program\n"
        "  --version\n", stderr);
  exit(2);
}

static char *read_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) die(0, "cannot open %s", path);
  Str s = {0};
  char buf[4096];
  size_t n;
  sput(&s, "%s", "");
  while ((n = fread(buf, 1, sizeof buf, f)) > 0) sput(&s, "%.*s", (int)n, buf);
  fclose(f);
  return s.d;
}

static int write_cb(void *ctx, const void *data, size_t len) { return fwrite(data, 1, len, ctx) == len ? 0 : -1; }

static void report(rch_diag_list *d, const char *what) {
  for (size_t i = 0; d && i < rch_diag_count(d) && i < 10; i++)
    fprintf(stderr, "flan: %s: %s %s\n", what, rch_diag_code(d, i), rch_diag_message(d, i));
}

/* prelude first so that user line numbers stay those of the user file */
static Program *load(const char *path) {
  Program *lib = parse(lex(flan_prelude));
  Program *user = parse(lex(read_file(path)));
  for (int i = 0; i < lib->funcs.n; i++) push(&user->funcs, lib->funcs.d[i]);
  return user;
}

/* IR text -> module -> object -> executable, all inside Raicho */
static void build(const char *ir, const Target *t, int optimise, const char *out) {
  rch_diag_list *diags = NULL;
  rch_module *m = rch_text_parse(rch_host_default(), ir, strlen(ir), &diags);
  if (!m) {
    report(diags, "internal IR error");
    exit(1);
  }
  if (rch_verify(m, RCH_VERIFY_FULL, &diags) != RCH_OK) {
    report(diags, "internal IR verification error");
    exit(1);
  }
  rch_pipeline *p = rch_pipeline_parse(optimise ? "FULL" : "O0");
  rch_obj *obj = NULL;
  unsigned opts = RCH_OPT_NO_DEBUG | RCH_OPT_NO_UNWIND;
  if (rch_compile_ex(m, rch_target_get(t->name), p, RCH_RA_QUALITY, opts, &obj, &diags) != RCH_OK) {
    report(diags, "code generation failed");
    exit(1);
  }
  FILE *f = fopen(out, "wb");
  if (!f) die(0, "cannot write %s", out);
  char err[256] = "";
  if (rch_obj_write_exe(obj, t->format, NULL, write_cb, f, err, sizeof err) != RCH_OK) {
    fclose(f);
    remove(out);
    die(0, "link failed: %s", err);
  }
  fclose(f);
#ifndef _WIN32
  chmod(out, 0755);
#endif
  rch_obj_free(obj);
  rch_pipeline_free(p);
  rch_module_free(m);
}

int main(int argc, char **argv) {
  const char *in = NULL, *out = NULL, *target = host_target();
  int emit_ir = 0, optimise = 1, unittest = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
    else if (!strcmp(argv[i], "--target") && i + 1 < argc) target = argv[++i];
    else if (!strcmp(argv[i], "--emit-ir")) emit_ir = 1;
    else if (!strcmp(argv[i], "-O0")) optimise = 0;
    else if (!strcmp(argv[i], "-O")) optimise = 1;
    else if (!strcmp(argv[i], "--unittest")) unittest = 1;
    else if (!strcmp(argv[i], "--version")) return puts("flanc 0.1.0"), 0;
    else if (argv[i][0] == '-' || in) usage();
    else in = argv[i];
  }
  if (!in) usage();
  const Target *t = NULL;
  for (size_t i = 0; i < sizeof targets / sizeof *targets; i++)
    if (!strcmp(targets[i].name, target)) t = &targets[i];
  if (!t) die(0, "unknown target %s", target);
  if (!out) {
    size_t n = strlen(in);
    if (n > 5 && !strcmp(in + n - 5, ".flan")) n -= 5;
    out = fmt("%.*s%s", (int)n, in, emit_ir ? ".rcht" : n == strlen(in) ? ".out" : t->suffix);
  }
  char *ir = compile_program(load(in), unittest);
  if (emit_ir) {
    FILE *f = fopen(out, "wb");
    if (!f) die(0, "cannot write %s", out);
    fputs(ir, f);
    fclose(f);
  } else {
    build(ir, t, optimise, out);
  }
  return 0;
}
