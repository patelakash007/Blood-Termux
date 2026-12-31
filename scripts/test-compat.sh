#!/usr/bin/env sh
set -eu
root="$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/blood-compat.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p "$tmp/remapped"

set --
wraps="$(sed -n 's/.*__wrap_\([A-Za-z0-9_]*\)(.*/\1/p' "$root/android-api28-compat.c" | sort -u)"
for name in $wraps; do
  set -- "$@" "-Wl,--wrap=$name"
done
"${CC:-clang}" -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow \
  "$root/tests/compat.c" "$@" -Wl,--wrap=dlsym -ldl -o "$tmp/test-compat"
TMPDIR="$tmp/remapped" "$tmp/test-compat"
echo "Compatibility path and missing-symbol tests passed"
