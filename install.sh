#!/usr/bin/env sh
# Native Android/Termux installer for Blood (patelakash007/Blood-Termux).
# Installs unmodified anomalyco/blood cross-compiled for android-arm64,
# verifies SHA-256 checksums, seals std-store on-phone, and optionally
# installs prebuilt CLI apps from anomalyco/blood/apps/.
set -eu

REPO="${BLOOD_TERMUX_REPO:-patelakash007/Blood-Termux}"
BLOOD_HOME="${BLOOD_HOME:-$HOME/.local/blood}"
BIN_DIR="${BLOOD_BIN_DIR:-$HOME/.local/bin}"
VERSION="latest"
INSTALL_APPS=0
SINGLE_APP=""
SKIP_SEAL=0
DO_UPDATE=0

say() { printf '%s\n' "$*"; }
err() { printf 'blood-termux: %s\n' "$*" >&2; }
die() { err "$*"; exit 1; }

usage() {
  cat <<'EOF'
Usage: install.sh [options]
  --version TAG   Install exact release tag (e.g. v0.0.28; default: latest)
  --update        Alias for installing the latest release (keeps .bak backup)
  --apps          Also install all prebuilt ready-made apps into ~/.local/bin
  --app NAME      Also install a single prebuilt app (e.g. --app bgrep)
  --skip-seal     Skip sealing std-store locally (only if already sealed)
  -h, --help      Show this help
EOF
}

is_valid_tag() {
  tag="$1"
  case "$tag" in
    ""|*..*|*[!A-Za-z0-9._-]*) return 1 ;;
  esac
  printf '%s\n' "$tag" | grep -Eq '^v[0-9]+\.[0-9]+\.[0-9]+([.-][0-9A-Za-z._-]+)?$'
}

sh_single_quote() {
  printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --version)
      if [ "$#" -lt 2 ] || [ -z "$2" ]; then
        die "--version needs a tag (e.g. v0.0.28)"
      fi
      VERSION="$2"
      shift 2
      ;;
    --version=*)
      VERSION="${1#--version=}"
      [ -n "$VERSION" ] || die "--version needs a tag (e.g. v0.0.28)"
      shift
      ;;
    --update)
      DO_UPDATE=1
      shift
      ;;
    --apps)
      INSTALL_APPS=1
      shift
      ;;
    --app)
      if [ "$#" -lt 2 ] || [ -z "$2" ]; then
        die "--app needs a name (e.g. bgrep)"
      fi
      SINGLE_APP="$2"
      shift 2
      ;;
    --app=*)
      SINGLE_APP="${1#--app=}"
      [ -n "$SINGLE_APP" ] || die "--app needs a name (e.g. bgrep)"
      shift
      ;;
    --skip-seal)
      SKIP_SEAL=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      die "Unknown option: $1 (try --help)"
      ;;
  esac
done

if [ -n "$SINGLE_APP" ]; then
  case "$SINGLE_APP" in
    *[!A-Za-z0-9._-]*|"."|".."|*..*|\
    blood|blood-android-arm64|blood-std-src-*|blood-extras-*|blood-apps-*|\
    SHA256SUMS.txt|*.tar.gz|*.tgz|*.txt|*.md)
      die "Invalid app name: $SINGLE_APP"
      ;;
  esac
fi

if [ "$INSTALL_APPS" -eq 1 ] && [ -n "$SINGLE_APP" ]; then
  die "Use either --apps or --app NAME, not both."
fi

case "$(uname -m)" in
  aarch64|arm64) ;;
  *) die "This installer is for arm64/aarch64 Android devices (detected: $(uname -m))." ;;
esac

for cmd in curl tar sha256sum mktemp; do
  command -v "$cmd" >/dev/null 2>&1 || die "Missing required tool: $cmd"
done

APPS_ONLY=0
if [ "$SKIP_SEAL" -eq 1 ] && [ "$DO_UPDATE" -eq 0 ] && [ -x "$BLOOD_HOME/blood-android-arm64" ]; then
  if [ "$INSTALL_APPS" -eq 1 ] || [ -n "$SINGLE_APP" ]; then
    APPS_ONLY=1
  fi
fi

if [ "$APPS_ONLY" -eq 0 ] && [ "$SKIP_SEAL" -eq 0 ]; then
  command -v "${BLOOD_CC:-clang}" >/dev/null 2>&1 || die "A C compiler is required for sealing. Set BLOOD_CC or run: pkg install clang"
fi

if [ "$VERSION" = "latest" ]; then
  TAG=""
  if command -v gh >/dev/null 2>&1 && gh auth status >/dev/null 2>&1; then
    TAG="$(gh api "repos/${REPO}/releases/latest" --jq '.tag_name' 2>/dev/null || true)"
  fi
  if [ -z "$TAG" ]; then
    TAG="$(curl -fsSL --connect-timeout 20 --max-time 30 "https://api.github.com/repos/${REPO}/releases/latest" 2>/dev/null | sed -n 's/.*"tag_name":[[:space:]]*"\([^"]*\)".*/\1/p' | head -n 1 || true)"
  fi
  if [ -z "$TAG" ]; then
    # Fallback that avoids unauthenticated REST API rate limits (common on mobile CGNAT)
    LOC="$(curl -fsSI --connect-timeout 20 --max-time 30 "https://github.com/${REPO}/releases/latest" 2>/dev/null | awk 'tolower($1)=="location:"{print $2}' | tr -d '\r' | tail -n 1 || true)"
    TAG="${LOC##*/}"
  fi
  [ -n "$TAG" ] || die "Could not determine latest release tag from ${REPO}."
else
  case "$VERSION" in
    v*) TAG="$VERSION" ;;
    *) TAG="v$VERSION" ;;
  esac
fi

is_valid_tag "$TAG" || die "Invalid release tag: $TAG"

BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"
WORK_BASE="${TMPDIR:-$HOME/.cache}"
mkdir -p "$WORK_BASE"
TMP="$(mktemp -d "$WORK_BASE/blood-termux.XXXXXX")"
STAGE_CLEANUP=0
SWAP_IN_PROGRESS=0
HAD_PREV=0
SWAPPED_BIN=0
SWAPPED_STD=0
SWAPPED_SHARE=0
BAK_NEW=""
APP_STAGE_NEW=""

rollback_live() {
  if [ "$SWAPPED_BIN" -eq 1 ]; then
    if [ "$HAD_PREV" -eq 1 ] && [ -f "$BLOOD_HOME/blood-android-arm64.bak" ]; then
      mv -f "$BLOOD_HOME/blood-android-arm64.bak" "$BLOOD_HOME/blood-android-arm64" 2>/dev/null || true
      err "Restored previous compiler from ${BLOOD_HOME}/blood-android-arm64.bak"
    else
      rm -f "$BLOOD_HOME/blood-android-arm64" 2>/dev/null || true
    fi
  fi
  if [ "$SWAPPED_STD" -eq 1 ]; then
    rm -rf "$BLOOD_HOME/std-store" 2>/dev/null || true
    if [ -d "$BLOOD_HOME/std-store.old" ]; then
      mv "$BLOOD_HOME/std-store.old" "$BLOOD_HOME/std-store" 2>/dev/null || true
    fi
  elif [ -d "$BLOOD_HOME/std-store.old" ] && [ ! -d "$BLOOD_HOME/std-store" ]; then
    mv "$BLOOD_HOME/std-store.old" "$BLOOD_HOME/std-store" 2>/dev/null || true
  fi
  if [ "$SWAPPED_SHARE" -eq 1 ]; then
    rm -rf "$BLOOD_HOME/share" 2>/dev/null || true
    if [ -d "$BLOOD_HOME/share.old" ]; then
      mv "$BLOOD_HOME/share.old" "$BLOOD_HOME/share" 2>/dev/null || true
    fi
  elif [ -d "$BLOOD_HOME/share.old" ] && [ ! -d "$BLOOD_HOME/share" ]; then
    mv "$BLOOD_HOME/share.old" "$BLOOD_HOME/share" 2>/dev/null || true
  fi
}

cleanup() {
  if [ "$SWAP_IN_PROGRESS" -eq 1 ]; then
    rollback_live
  fi
  if [ -n "$TMP" ]; then rm -rf "$TMP" || true; fi
  if [ -n "$BAK_NEW" ]; then rm -f "$BAK_NEW" || true; fi
  if [ -n "$APP_STAGE_NEW" ]; then rm -f "$APP_STAGE_NEW" || true; fi
  if [ "$STAGE_CLEANUP" -eq 1 ]; then
    rm -rf "$BLOOD_HOME/blood-android-arm64.new" "$BLOOD_HOME/std-store.new" "$BLOOD_HOME/share.new" || true
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

say "Installing Blood ${TAG} for native Termux (android-arm64)..."

download() {
  name="$1"
  say "  Downloading ${name}..."
  curl -fsSL --retry 3 --connect-timeout 20 -o "$TMP/$name" "${BASE_URL}/${name}" \
    || die "Failed to download ${name} from ${BASE_URL}/${name}"
}

verify_sha256() {
  name="$1"
  expected="$(awk -v f="$name" '{ sub(/\r$/, "") } $2 == f || $2 == "*" f { print $1; exit }' "$TMP/SHA256SUMS.txt")"
  [ -n "$expected" ] || die "Missing checksum for ${name} in SHA256SUMS.txt"
  actual="$(sha256sum "$TMP/$name" | awk '{ print $1 }')"
  [ "$expected" = "$actual" ] || die "SHA-256 mismatch for ${name}! Expected ${expected}, got ${actual}"
}

download "SHA256SUMS.txt"

mkdir -p "$BLOOD_HOME" "$BIN_DIR"
BLOOD_HOME="$(cd "$BLOOD_HOME" && pwd -P)"
BIN_DIR="$(cd "$BIN_DIR" && pwd -P)"

if [ "$APPS_ONLY" -eq 0 ]; then
  STAGE_CLEANUP=1
  download "blood-android-arm64"
  verify_sha256 "blood-android-arm64"

  if [ "$SKIP_SEAL" -eq 0 ]; then
    download "blood-std-src-${TAG}.tar.gz"
    verify_sha256 "blood-std-src-${TAG}.tar.gz"
  fi

  EXTRAS_NAME="blood-extras-${TAG}.tar.gz"
  if awk -v f="$EXTRAS_NAME" '{ sub(/\r$/, "") } $2 == f || $2 == "*" f { found=1 } END { exit !found }' "$TMP/SHA256SUMS.txt"; then
    download "$EXTRAS_NAME"
    verify_sha256 "$EXTRAS_NAME"
  else
    EXTRAS_NAME=""
  fi

  # Stage the new compiler, verify it runs, and seal std-store before modifying the live install.
  chmod 755 "$TMP/blood-android-arm64"
  rm -f "$BLOOD_HOME/blood-android-arm64.new"
  mv -f "$TMP/blood-android-arm64" "$BLOOD_HOME/blood-android-arm64.new"

  if ! PRE_SMOKE_OUT="$("$BLOOD_HOME/blood-android-arm64.new" --version 2>&1)"; then
    die "Downloaded compiler failed smoke check: ${PRE_SMOKE_OUT}"
  fi

  if [ "$SKIP_SEAL" -eq 0 ]; then
    say "Sealing std-store locally on your phone (takes ~1-2 min)..."
    mkdir -p "$TMP/std-src"
    tar xzf "$TMP/blood-std-src-${TAG}.tar.gz" -C "$TMP/std-src"
    rm -rf "$BLOOD_HOME/std-store.new"
    (
      cd "$TMP/std-src"
      BLOOD_JOBS="${BLOOD_JOBS:-4}" BLOOD_CC="${BLOOD_CC:-$(command -v clang)}" \
        "$BLOOD_HOME/blood-android-arm64.new" build --std-store "$BLOOD_HOME/std-store.new"
    )
  fi

  if [ -n "$EXTRAS_NAME" ]; then
    rm -rf "$BLOOD_HOME/share.new" "$TMP/extras"
    mkdir -p "$BLOOD_HOME/share.new" "$TMP/extras"
    tar xzf "$TMP/$EXTRAS_NAME" -C "$TMP/extras"
    if [ -d "$TMP/extras/share" ]; then
      cp -R "$TMP/extras/share/." "$BLOOD_HOME/share.new/"
    fi
    for f in LICENSE UNICODE-LICENSE.txt THIRD-PARTY-NOTICES.md; do
      [ -f "$TMP/extras/$f" ] && cp "$TMP/extras/$f" "$BLOOD_HOME/share.new/$f"
    done
  fi

  # Back up and replace compiler first, then swap std-store and share via .old.
  # Keep .old backups and SWAP_IN_PROGRESS=1 until the post-install smoke check passes
  # so any error or signal rolls back cleanly in cleanup().
  HAD_PREV=0
  if [ -f "$BLOOD_HOME/blood-android-arm64" ]; then
    HAD_PREV=1
    BAK_NEW="$BLOOD_HOME/blood-android-arm64.bak.new.$$"
    cp -f "$BLOOD_HOME/blood-android-arm64" "$BAK_NEW"
    mv -f "$BAK_NEW" "$BLOOD_HOME/blood-android-arm64.bak"
    BAK_NEW=""
  fi

  SWAP_IN_PROGRESS=1
  SWAPPED_BIN=1
  mv -f "$BLOOD_HOME/blood-android-arm64.new" "$BLOOD_HOME/blood-android-arm64"

  if [ "$SKIP_SEAL" -eq 0 ]; then
    rm -rf "$BLOOD_HOME/std-store.old"
    if [ -d "$BLOOD_HOME/std-store" ]; then
      mv "$BLOOD_HOME/std-store" "$BLOOD_HOME/std-store.old"
    fi
    SWAPPED_STD=1
    mv "$BLOOD_HOME/std-store.new" "$BLOOD_HOME/std-store"
  fi

  if [ -n "$EXTRAS_NAME" ]; then
    rm -rf "$BLOOD_HOME/share.old"
    if [ -d "$BLOOD_HOME/share" ]; then
      mv "$BLOOD_HOME/share" "$BLOOD_HOME/share.old"
    fi
    SWAPPED_SHARE=1
    mv "$BLOOD_HOME/share.new" "$BLOOD_HOME/share"
  fi

  if ! SMOKE_OUT="$("$BLOOD_HOME/blood-android-arm64" --version 2>&1)"; then
    err "Installed compiler failed smoke check: ${SMOKE_OUT}"
    exit 1
  fi

  SWAP_IN_PROGRESS=0
  STAGE_CLEANUP=0
  rm -rf "$BLOOD_HOME/std-store.old" "$BLOOD_HOME/share.old"

  QUOTED_BLOOD_HOME="$(sh_single_quote "$BLOOD_HOME")"
  APP_STAGE_NEW="$BIN_DIR/.blood.new.$$"
  cat > "$APP_STAGE_NEW" <<EOF
#!/usr/bin/env sh
set -eu
DEFAULT_BLOOD_HOME=${QUOTED_BLOOD_HOME}
BLOOD_HOME="\${BLOOD_HOME:-\$DEFAULT_BLOOD_HOME}"
export BLOOD_STD_STORE="\${BLOOD_STD_STORE:-\$BLOOD_HOME/std-store}"
if [ -z "\${BLOOD_CC:-}" ] && command -v clang >/dev/null 2>&1; then
  export BLOOD_CC="\$(command -v clang)"
fi
if [ -z "\${BLOOD_WASM_LD:-}" ] && command -v wasm-ld >/dev/null 2>&1; then
  export BLOOD_WASM_LD="\$(command -v wasm-ld)"
fi
exec "\$BLOOD_HOME/blood-android-arm64" "\$@"
EOF
  chmod 755 "$APP_STAGE_NEW"
  mv -f "$APP_STAGE_NEW" "$BIN_DIR/blood"
  APP_STAGE_NEW=""
fi

install_app_atomic() {
  src="$1"
  app_name="$2"
  APP_STAGE_NEW="$BIN_DIR/.${app_name}.new.$$"
  cp -f "$src" "$APP_STAGE_NEW"
  chmod 755 "$APP_STAGE_NEW"
  mv -f "$APP_STAGE_NEW" "$BIN_DIR/$app_name"
  APP_STAGE_NEW=""
}

if [ "$INSTALL_APPS" -eq 1 ]; then
  APPS_TAR="blood-apps-${TAG}-android-arm64.tar.gz"
  download "$APPS_TAR"
  verify_sha256 "$APPS_TAR"
  mkdir -p "$TMP/apps"
  tar xzf "$TMP/$APPS_TAR" -C "$TMP/apps"
  for bin in "$TMP/apps/"*; do
    [ -f "$bin" ] || continue
    app_base="$(basename "$bin")"
    case "$app_base" in
      blood|blood-android-arm64|SHA256SUMS.txt) continue ;;
    esac
    install_app_atomic "$bin" "$app_base"
  done
  say "Installed prebuilt apps into ${BIN_DIR}."
elif [ -n "$SINGLE_APP" ]; then
  download "$SINGLE_APP"
  verify_sha256 "$SINGLE_APP"
  install_app_atomic "$TMP/$SINGLE_APP" "$SINGLE_APP"
  say "Installed ${SINGLE_APP} into ${BIN_DIR}/${SINGLE_APP}."
fi

say ""
if [ "$APPS_ONLY" -eq 1 ]; then
  say "Done!"
else
  say "Done! Installed:"
  if [ -x "$BIN_DIR/blood" ]; then
    "$BIN_DIR/blood" --version
  else
    "$BLOOD_HOME/blood-android-arm64" --version
  fi
  if [ -d "$BLOOD_HOME/share/skill" ]; then
    say "Version-matched AI skill saved at: ${BLOOD_HOME}/share/skill"
  fi
  if [ "$SKIP_SEAL" -eq 1 ] && [ ! -d "$BLOOD_HOME/std-store" ]; then
    say "Note: std-store is not sealed yet at ${BLOOD_HOME}/std-store (run without --skip-seal)."
  fi
fi

case ":${PATH}:" in
  *":${BIN_DIR}:"*) ;;
  *)
    say ""
    say "Note: ${BIN_DIR} is not on your PATH yet. Add this to ~/.bashrc or ~/.zshrc:"
    say "  export PATH=\"${BIN_DIR}:\$PATH\""
    ;;
esac
