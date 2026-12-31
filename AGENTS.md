# AGENTS.md

Guidelines for contributors and coding agents working in **`Blood-Termux`**.

## What This Repo Is

- A minimal build, packaging, and installer repository for running **unmodified** [`anomalyco/blood`](https://github.com/anomalyco/blood) directly in **Termux on Android (`arm64-v8a` / API 28+)** without `PRoot`, `glibc-runner`, or a fork of Blood.
- Compiled binaries are **never** committed to Git; they are built on GitHub Actions and published to **GitHub Releases**.

## Repository Layout

| Path | Purpose |
|---|---|
| `android-api28-compat.c` | Single-file Bionic API 28 + Termux shim linked into `blood-android-arm64` (and used as a fallback for apps that need it) |
| `.github/workflows/build-android.yml` | Every-6-hours (`0 */6 * * *` UTC) + manual GitHub Actions workflow that builds the compiler, all `apps/*`, `std-src`, extras, checksums, and release notes |
| `.github/workflows/check.yml` | Fast push/PR validation workflow (NDK API 28 & 34 `clang -Werror...`, `sh -n`, `bash -n`, `shellcheck -s sh`, installer arg smoke tests, `--wrap` parity, YAML lint, and workflow `shellcheck`) |
| `scripts/test-{compat,install}.sh`, `tests/compat.c` | Offline regression checks for path remapping, absent libc symbols, installer rollback, and signals |
| `scripts/test-release.py` | Offline workflow regression for incomplete releases, draft publication, and interrupted-upload recovery (Python, PyYAML, jq) |
| `install.sh` | POSIX Termux installer with SHA-256 verification, atomic compiler/std-store/launcher swap, and optional prebuilt app install |
| `README.md` | User-facing documentation (keep calm, plain-English, and easy to scan for Termux users) |
| `.gitignore` | Ignores local build artifacts, staging directories, checksums, and upstream clones |
| `LICENSE` | MIT License for this repo's scripts and shim |

## Where Things Live on a Termux Device

- **`~/Blood-Termux`** — this small Git repo (recipe files only).
- **`~/.local/blood/`** — installed `blood-android-arm64`, `.bak` backup, sealed `std-store/`, and flattened `share/` (`skill/`, `migrations/`, upstream licenses).
- **`~/.local/bin/`** — `blood` launcher and any prebuilt CLI apps the user chose to install (`bgrep`, `bfd`, `bjq`, etc.).

## Rules & Invariants

1. **Do not fork or patch `anomalyco/blood` source.** Put Android/Termux compatibility fixes in `android-api28-compat.c` unless an upstream bug blocks the shim completely.
2. **Never commit binaries or build artifacts** (`blood-android-arm64`, `*.o`, `std-store/`, `apps/`, tarballs, or upstream clones).
3. **Keep `android-api28-compat.c` warning-free.** Verify with `clang -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -fPIC -c android-api28-compat.c -o /dev/null` (or a temp `.o` file).
4. **Keep `install.sh` POSIX `sh`, fail-closed, and safe:**
   - Validate `SHA256SUMS.txt` before replacing any live files.
   - Stage `blood-android-arm64.new`, `std-store.new`, and `share.new` **before** swapping over the live install; smoke-check `blood-android-arm64.new --version` pre-swap, back up and swap the compiler, keep `std-store.old` and `share.old` until the post-swap `--version` smoke check passes (rolling back automatically on failure or signal), remove `.new` staging paths on failure, and write `$BIN_DIR/blood` atomically via temp file + `mv -f`.
   - Canonicalize `BLOOD_HOME` and `BIN_DIR` with `pwd -P` and single-quote the baked `BLOOD_HOME` in `$BIN_DIR/blood` so relative paths, special characters, and spaces are handled safely.
   - Keep `share/` flat (`share/skill/`, `share/migrations/`, licenses directly under `share/`), and use POSIX `cp -R` (not `cp -r`).
   - Keep `--skip-seal --app <name>` / `--skip-seal --apps` fast (skip re-downloading the compiler and requiring `clang` when already installed and `--update` is not passed).
   - Validate `TAG` strictly (`^v[0-9]+\.[0-9]+\.[0-9]+([.-][0-9A-Za-z._-]+)?$`, rejecting `..`, `/`, and shell metacharacters), reject empty `--app`/`--version` values, and guard app names against path traversal and reserved release/launcher names (while allowing `blood-*` CLI apps such as `blood-loc`, `blood-sd`, and `blood-tools`).
   - Always check `sh -n install.sh`, `bash -n install.sh`, and `shellcheck -s sh install.sh`.
5. **Keep `.github/workflows/build-android.yml` resilient:**
   - Scope top-level `permissions: contents: read` with `persist-credentials: false` on checkout, and isolate release publishing in a separate `publish-release` job (`permissions: contents: write`) that re-verifies `SHA256SUMS.txt` and uploads `SHA256SUMS.txt` last.
   - Keep releases draft during asset replacement and publish only after the checksum upload succeeds. Scheduled builds skip only public releases with nonempty compiler, std-src, extras, and checksum assets; draft or incomplete releases are rebuilt.
   - Pass `steps.ver.outputs.*` through `env:` (never direct `${{ ... }}` interpolation in `run:`) and validate `TAG` strictly.
   - Verify the compiler **and every built app** are ARM `aarch64` ELFs using `/system/bin/linker64` with no `libc.so.6` / `ld-linux` dependency (without `pipefail` + `grep -q` SIGPIPE hazards).
   - Discover `apps/*` dynamically from `entry:` in each `package.blood` (e.g. `bsqlite` → `bsqlitecli.main`).
   - Build each app independently (`pure` first, `shim` fallback); log skipped apps with `grep -h` (preferring `undefined symbol` lines, no runner absolute paths).
   - Download the host Blood `linux-x86_64` tarball directly and verify it against upstream `SHA256SUMS.txt` (never execute an unverified remote installer), and skip linking `compat.o` in `shim/clang` for `-c`/`-S`/`-E`/`-M`/`-MM`/`-v`/`--version`/`-dumpmachine`/`-dumpversion`/`-print-*`.
   - Always package `blood-std-src-$TAG.tar.gz` (`std/`, `package.blood`, minimal `workspace.blood`), `blood-extras-$TAG.tar.gz`, `blood-apps-$TAG-android-arm64.tar.gz`, individual app binaries, and `SHA256SUMS.txt` (generated outside `$UPLOAD` to avoid glob races).
   - Validate YAML syntax and workflow `shellcheck` after edits.
6. **Keep `README.md` welcoming and concise.** Avoid hype or defensive taglines; write clearly for Termux users who may be new to Blood.
7. **Always verify before pushing**, and remember GitHub's `raw.githubusercontent.com` caches for a few minutes after a push.

## Quick Verification Commands

```sh
sh -n install.sh
sh scripts/test-compat.sh
sh scripts/test-install.sh
python3 scripts/test-release.py
shellcheck -s sh install.sh
clang -O2 -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -fPIC -c android-api28-compat.c -o "$TMPDIR/compat.o" && rm -f "$TMPDIR/compat.o"
python3 -c "import glob, yaml; [yaml.safe_load(open(p)) for p in sorted(glob.glob('.github/workflows/*.yml'))]; print('YAML ok')"
```

## Common User Tasks

When a user points you to this file and asks to update or install Blood on Termux:

- **Update the Blood compiler to the latest release** (keeps `.bak` backup, verifies SHA-256, re-seals `std-store/`):
  `sh ~/Blood-Termux/install.sh --update`
  *(or remotely: `curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --update`)*
- **Install one prebuilt CLI app** (fast; skips re-downloading the compiler when Blood is already installed):
  `sh ~/Blood-Termux/install.sh --skip-seal --app <name>` *(e.g. `bgrep`, `bfd`, `bjq`, `bcsv`, `bsqlite`)*
- **Install all prebuilt CLI apps:**
  `sh ~/Blood-Termux/install.sh --skip-seal --apps`
- **Check for a newer upstream Blood release and build it on GitHub Actions:**
  Compare `gh api repos/anomalyco/blood/releases/latest --jq '.tag_name'` with `gh release list --repo patelakash007/Blood-Termux --limit 1`. If newer, run:
  `gh workflow run build-android.yml --repo patelakash007/Blood-Termux -f version=latest -f publish_release=true`
- **Sync this recipe repo only** (does not modify `~/.local/blood/` or installed apps):
  `git -C ~/Blood-Termux pull`
- **Compile a local Blood project for Termux:**
  `blood check && blood test --engine vm && blood build --release --target android-arm64 -o <out>`
  *(If upgrading a project from an older Blood version, check `~/.local/blood/share/migrations/UPGRADE.md` first.)*

## Notes

- Pre-alpha upstream warning: `anomalyco/blood` has no backward compatibility before `1.0`, and its cryptography/TLS modules are unaudited. Keep that notice visible in `README.md` and release notes.
- Upstream issue [`anomalyco/blood#6643`](https://github.com/anomalyco/blood/issues/6643) tracks the ELF self-hash mismatch under `glibc-runner`.
