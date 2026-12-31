#!/usr/bin/env sh
# Offline installer tests. All binaries, downloads, and install paths are fake.
set -eu
root="$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/blood-install.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p "$tmp/stubs" "$tmp/assets" "$tmp/source/std"
export TEST_ASSETS="$tmp/assets"
export TEST_REAL_MV
TEST_REAL_MV="$(command -v mv)"
cat > "$tmp/stubs/uname" <<'EOF'
#!/bin/sh
echo aarch64
EOF
cat > "$tmp/stubs/curl" <<'EOF'
#!/bin/sh
set -eu
out=""
url=""
while [ "$#" -gt 0 ]; do
  case "$1" in
    -o) out="$2"; shift 2 ;;
    https://*) url="$1"; shift ;;
    *) shift ;;
  esac
done
cp "$TEST_ASSETS/${url##*/}" "$out"
EOF
cat > "$tmp/stubs/mv" <<'EOF'
#!/bin/sh
case "${1:-}" in
  */std-store.new)
    if [ "${TEST_FAIL_SWAP:-}" = error ]; then exit 1; fi
    if [ "${TEST_FAIL_SWAP:-}" = signal ]; then kill -TERM "$PPID"; exit 1; fi
    ;;
esac
exec "$TEST_REAL_MV" "$@"
EOF
chmod +x "$tmp/stubs/"*
printf 'test fixture\n' > "$tmp/source/package.blood"
tar czf "$tmp/assets/blood-std-src-v0.0.28.tar.gz" -C "$tmp/source" .

payload() {
  cat > "$tmp/assets/blood-android-arm64" <<EOF
#!/bin/sh
set -eu
if [ "\${1:-}" = build ]; then
  mkdir -p "\$3"
  echo '$1' > "\$3/version"
else
  echo 'blood $1'
  exit '$2'
fi
EOF
  chmod +x "$tmp/assets/blood-android-arm64"
  (cd "$tmp/assets" && sha256sum blood-android-arm64 blood-std-src-v0.0.28.tar.gz > SHA256SUMS.txt)
}

install_one() {
  (cd "$tmp" && PATH="$tmp/stubs:$PATH" BLOOD_HOME="blood home'quoted" \
    BLOOD_BIN_DIR="bin dir" BLOOD_CC="$tmp/stubs/uname" \
    sh "$root/install.sh" --version v0.0.28)
}

check_live() {
  [ "$("$tmp/bin dir/blood" --version)" = "blood $1" ]
  [ "$(cat "$tmp/blood home'quoted/std-store/version")" = "$1" ]
  [ ! -e "$tmp/blood home'quoted/std-store.old" ]
  [ ! -e "$tmp/blood home'quoted/std-store.new" ]
}

payload first 0
install_one >/dev/null
check_live first
payload second 0
install_one >/dev/null
check_live second
[ "$("$tmp/blood home'quoted/blood-android-arm64.bak" --version)" = 'blood first' ]

# Pre-swap smoke failure must preserve the live compiler AND its backup.
payload broken 1
if install_one > "$tmp/out" 2>&1; then echo 'Broken compiler accepted' >&2; exit 1; fi
check_live second
[ "$("$tmp/blood home'quoted/blood-android-arm64.bak" --version)" = 'blood first' ]

# A failed/signal-interrupted directory swap must restore the entire install.
payload third 0
for failure in error signal; do
  if TEST_FAIL_SWAP="$failure" install_one > "$tmp/out" 2>&1; then
    echo "Failed swap accepted: $failure" >&2
    exit 1
  fi
  check_live second
done
echo 'Installer fresh/update, smoke failure, rollback, signals, and quoted relative paths passed'
