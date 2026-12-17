#!/bin/sh
# Compile every case and compare its output. usage: tests/run.sh path/to/flanc [target [runner]]
FLANC=$1
TARGET=$2
RUNNER=$3
DIR=$(dirname "$0")/cases
TMP=${TMPDIR:-/tmp}/flan-test.$$
mkdir -p "$TMP"
fail=0
for src in "$DIR"/*.flan; do
  name=$(basename "$src" .flan)
  for opt in -O -O0; do
    if "$FLANC" $opt ${TARGET:+--target $TARGET} "$src" -o "$TMP/$name" &&
       $RUNNER "$TMP/$name" | tr -d '\r' | diff -u "$DIR/$name.out" - ; then
      echo "ok   $name $opt $TARGET"
    else
      echo "FAIL $name $opt $TARGET"
      fail=1
    fi
  done
done
rm -rf "$TMP"
exit $fail
