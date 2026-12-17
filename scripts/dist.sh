#!/bin/sh
# Cross-build flanc for every host using `zig cc` (pip install ziglang).
set -e
ZIG=${ZIG:-"python3 -m ziglang"}
for spec in x86_64-linux-musl:linux aarch64-linux-musl:linux riscv64-linux-musl:linux \
            x86_64-windows-gnu:windows x86_64-macos:macos aarch64-macos:macos; do
  triple=${spec%:*}
  os=${spec#*:}
  ext=
  [ "$os" = windows ] && ext=.exe
  mkdir -p "dist/$triple"
  echo "== $triple"
  $ZIG cc -target "$triple" -std=c11 -O2 -s -ffp-contract=off -Isrc \
    -Ithird_party/raicho/include -Ithird_party/raicho/src \
    src/*.c third_party/raicho/src/*/*.c "third_party/raicho/host/$os.c" \
    -o "dist/$triple/flanc$ext" -lm
done
