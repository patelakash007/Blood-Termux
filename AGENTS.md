# AGENTS.md

Guidelines for contributors and coding agents working in **`Blood-Termux`**.

## What This Repo Is

- A minimal build, packaging, and installer repository for running **unmodified** [`anomalyco/blood`](https://github.com/anomalyco/blood) directly in **Termux on Android (`arm64-v8a` / API 28+)** without `PRoot`, `glibc-runner`, or a fork of Blood.
- Compiled binaries are **never** committed to Git; they are built on GitHub Actions and published to **GitHub Releases**.

## Repository Layout

| Path | Purpose |
|---|---|
| `android-api28-compat.c` | Single-file Bionic API 28 + Termux shim linked into `blood-android-arm64` (and used as a fallback for apps that need it) |
| `.github/workflows/build-android.yml` | Weekly + manual GitHub Actions workflow that builds the compiler, all `apps/*`, `std-src`, extras, checksums, and release notes |
| `install.sh` | POSIX Termux installer with SHA-256 verification, atomic compiler/std-store swap, and optional prebuilt app install |
| `README.md` | User-facing documentation (keep calm, plain-English, and easy to scan for Termux users) |
| `LICENSE` | MIT License for this repo's scripts and shim |

## Where Things Live on a Termux Device

- **`~/Blood-Termux`** — this small Git repo (recipe files only).
- **`~/.local/blood/`** — installed `blood-android-arm64`, `.bak` backup, sealed `std-store/`, and flattened `share/` (`skill/`, `migrations/`, upstream licenses).
- **`~/.local/bin/`** — `blood` launcher and any prebuilt CLI apps the user chose to install (`bgrep`, `bfd`, `bjq`, etc.).

## Rules & Invariants

1. **Do not fork or patch `anomalyco/blood` source.** Put Android/Termux compatibility fixes in `android-api28-compat.c` unless an upstream bug blocks the shim completely.
2. **Never commit binaries or build artifacts** (`blood-android-arm64`, `*.o`, `std-store/`, `apps/`, tarballs, or upstream clones).
3. **Keep `android-api28-compat.c` warning-free.** Verify with `clang -O2 -Wall -Wextra -Werror -fPIC -c android-api28-compat.c -o /dev/null` (or a temp `.o` file).
4. **Keep `install.sh` POSIX `sh`, fail-closed, and safe:**
   - Validate `SHA256SUMS.txt` before replacing any live files.
   - Stage the new compiler (`blood-android-arm64.new`) and seal `std-store.new` **before** swapping over the live install, keeping `.bak` of the previous compiler.
   - Bake the resolved `BLOOD_HOME` into `$BIN_DIR/blood` so custom install directories keep working without env vars.
   - Keep `share/` flat (`share/skill/`, `share/migrations/`, licenses directly under `share/`).
   - Keep `--skip-seal --app <name>` / `--skip-seal --apps` fast (skip re-downloading the compiler when already installed and `--update` is not passed).
   - Guard user-supplied app names and tags against path traversal.
   - Always check `sh -n install.sh`.
5. **Keep `.github/workflows/build-android.yml` resilient:**
   - Verify the built compiler is an ARM `aarch64` ELF using `/system/bin/linker64` with no `libc.so.6` / `ld-linux` dependency.
   - Discover `apps/*` dynamically from `entry:` in each `package.blood` (e.g. `bsqlite` → `bsqlitecli.main`).
   - Build each app independently (`pure` first, `shim` fallback); log skipped apps with `grep -h` (no runner absolute paths).
   - Always package `blood-std-src-$TAG.tar.gz` (`std/`, `package.blood`, minimal `workspace.blood`), `blood-extras-$TAG.tar.gz`, `blood-apps-$TAG-android-arm64.tar.gz`, individual app binaries, and `SHA256SUMS.txt`.
   - Validate YAML syntax after edits.
6. **Keep `README.md` welcoming and concise.** Avoid hype or defensive taglines; write clearly for Termux users who may be new to Blood.
7. **Always verify before pushing**, and remember GitHub's `raw.githubusercontent.com` caches for a few minutes after a push.

## Quick Verification Commands

```sh
sh -n install.sh
clang -O2 -Wall -Wextra -Werror -fPIC -c android-api28-compat.c -o "$TMPDIR/compat.o" && rm -f "$TMPDIR/compat.o"
python3 -c "import yaml; yaml.safe_load(open('.github/workflows/build-android.yml')); print('YAML ok')"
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
