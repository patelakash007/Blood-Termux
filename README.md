# Blood-Termux

Run **unmodified [`anomalyco/blood`](https://github.com/anomalyco/blood)** natively on **Android / Termux (`arm64-v8a`)**.

**Zero `PRoot`. Zero `grun`. Zero glibc. Zero fork of Blood.**

> **Pre-alpha warning:** Blood is early pre-alpha with no backward compatibility before 1.0. Cryptography and TLS are unaudited — do not use them in production.

---

## Requirements

- Android 9+ (`API 28+`), 64-bit ARM (`arm64-v8a` / `aarch64`)
- [Termux](https://termux.dev)
- `pkg install clang` *(optional: `pkg install lld` if building WebAssembly)*

---

## Quick Install

Install the native Blood compiler + seal its `std-store/` locally on your phone:

```sh
pkg install clang
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh
```

### Install Ready-Made Apps Too

Every release also cross-compiles Blood's built-in CLI tools (`apps/*` such as `bgrep`, `bfd`, `bjq`, `bcsv`, `bsqlite`, `bdu`, `bbat`, `bdiff`, `bwc`, `bsort`, `bhash`, and more — see each release's notes for the exact built/skipped list):

```sh
# Install Blood + ALL prebuilt Termux apps
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --apps

# Or install just one app (e.g. bgrep)
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --app bgrep
```

### Update Later

```sh
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --update
```

*(Your previous compiler is backed up at `~/.local/blood/blood-android-arm64.bak`, and every download is verified against `SHA256SUMS.txt` before replacing anything.)*

### Pin a Specific Version

```sh
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --version v0.0.25
```

---

## Using Blood on Termux

The installer places a small `blood` launcher in `~/.local/bin/blood` that automatically sets `BLOOD_STD_STORE`, `BLOOD_CC` (Termux `clang`), and `BLOOD_WASM_LD` (`wasm-ld` if installed).

```sh
blood new hello && cd hello
blood check
blood test --engine vm
blood build --release --target android-arm64 -o hello
./hello
```

> Programs compiled with `--target android-arm64` are plain native Android binaries (`/system/bin/linker64`).

---

## What's Inside Each Release

| Asset | Purpose |
|---|---|
| `blood-android-arm64` | Pure native Termux Blood compiler |
| `blood-std-src-vX.Y.Z.tar.gz` | Minimal `std/` sources (~5 MB) used by `install.sh` to seal `std-store/` on-phone |
| `blood-extras-vX.Y.Z.tar.gz` | Version-matched AI skill (`share/skill/`), migration docs (`share/migrations/`), and upstream licenses |
| `blood-apps-vX.Y.Z-android-arm64.tar.gz` | All Android-ready CLI apps bundled together |
| `<app>` (e.g. `bgrep`, `bfd`, `bjq`) | Individual prebuilt CLI app binaries |
| `SHA256SUMS.txt` | SHA-256 checksums for every file in the release |

---

## Why This Repo Exists (The 4 Fixes)

Official Linux builds of Blood require glibc and hit upstream issue [`anomalyco/blood#6643`](https://github.com/anomalyco/blood/issues/6643) (self-hash check mismatch) under `glibc-runner`.

This repo stays tiny and never forks Blood's source code. Instead, [`.github/workflows/build-android.yml`](.github/workflows/build-android.yml) compiles unmodified `anomalyco/blood` with the Android NDK (API 28) and links a single 160-line C shim ([`android-api28-compat.c`](android-api28-compat.c)):

| Fix | Why Android/Termux Needs It |
|---|---|
| `/tmp` → `$TMPDIR` | Android has no writable `/tmp`; redirects temp paths to Termux's `$TMPDIR`. |
| `O_RDONLY` → `O_PATH` | Android blocks listing parent directories like `/data`; falls back to `O_PATH` on `EACCES`. |
| `faccessat` fallback | Retries with `flags = 0` when Android rejects `AT_EACCESS` / `AT_SYMLINK_NOFOLLOW`. |
| 4 API 28 symbol shims | Routes `copy_file_range` & `memfd_create` via Linux syscalls; stubs `getloadavg` & `dlinfo` (`ENOSYS`). |

`std-store/` is then sealed once locally on the phone so its BLAKE3 self-hash matches the native `blood-android-arm64` binary.

---

## Triggering Builds

- **Automatic:** checks weekly (Monday `06:00 UTC`) and only builds if upstream `anomalyco/blood` has a newer release not yet published here.
- **Manual:** go to **Actions → Build Blood for Android/Termux → Run workflow** and enter `latest` or any tag (e.g. `v0.0.25`).

---

## Credits & License

- Scripts and `android-api28-compat.c` in this repo are licensed under the [MIT License](LICENSE).
- Blood itself is built unmodified from [`anomalyco/blood`](https://github.com/anomalyco/blood) and remains under its upstream license (included inside each release's `blood-extras-*.tar.gz`).
