# Blood-Termux

Run [`anomalyco/blood`](https://github.com/anomalyco/blood) directly in **Termux on Android (`arm64-v8a`)** — no `PRoot`, no `glibc-runner`, and no fork of Blood.

Every release is built on GitHub Actions from unmodified upstream `anomalyco/blood` using the Android NDK (API 28) plus a small compatibility shim, and includes both the compiler and Blood's prebuilt CLI tools.

> **Note:** Blood is pre-alpha software and may introduce breaking changes before `1.0`. Its cryptography and TLS modules are unaudited and should not be used in production.

---

## Requirements

- Android 9+ (`API 28+`), 64-bit ARM (`arm64-v8a` / `aarch64`)
- [Termux](https://termux.dev)
- `pkg install clang` *(optional: `pkg install lld` if you want to build WebAssembly)*

---

## Install

```sh
pkg install clang
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh
```

This downloads the latest release, verifies every file with `SHA256SUMS.txt`, builds Blood's local standard library store (`std-store/`, ~200 MB on disk) on your phone (~1–2 minutes), and places a `blood` launcher in `~/.local/bin/blood`.

If Termux says `blood: command not found`, add `~/.local/bin` to your `PATH` and restart Termux (or run `source ~/.bashrc`):

```sh
echo 'export PATH="$HOME/.local/bin:$PATH"' >> ~/.bashrc
```

### Ready-Made CLI Tools

Each release also includes prebuilt Android binaries for Blood's bundled command-line tools — such as `bgrep`, `bfd`, `bjq`, `bcsv`, `bsqlite`, `bdu`, `bbat`, `bdiff`, `bsort`, `bwc`, and `bhash` (see each release page for the full list).

```sh
# Fresh install: compiler + all prebuilt tools
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --apps

# Fresh install: compiler + one tool (example: bgrep)
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --app bgrep

# Already installed? Add a tool without re-sealing std-store
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --skip-seal --app bgrep
```

### Update or Pin a Version

```sh
# Update to the latest release (backs up the previous binary to .bak)
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --update

# Install a specific release tag
curl -fsSL https://raw.githubusercontent.com/patelakash007/Blood-Termux/main/install.sh | sh -s -- --version v0.0.25
```

---

## Quick Start

The `~/.local/bin/blood` launcher automatically configures `BLOOD_STD_STORE`, `BLOOD_CC` (Termux `clang`), and `BLOOD_WASM_LD` (`wasm-ld`, if installed).

```sh
blood new hello && cd hello
blood check
blood test --engine vm
blood build --release --target android-arm64 -o hello
./hello
```

- Programs built with `--target android-arm64` are regular Android executables (`/system/bin/linker64`).
- Built-in docs: run `blood guide` or `blood guide std`.
- If you use AI coding agents, the version-matched Blood skill is installed at `~/.local/blood/share/skill/`.
- Upgrade notes and API diffs are saved at `~/.local/blood/share/migrations/`.

---

## Release Files

| File | What it is |
|---|---|
| `blood-android-arm64` | Native Termux Blood compiler |
| `blood-std-src-vX.Y.Z.tar.gz` | Minimal `std/` sources (~5 MB) used to set up `std-store/` on your phone |
| `blood-extras-vX.Y.Z.tar.gz` | Version-matched AI skill, migration docs, and upstream licenses |
| `blood-apps-vX.Y.Z-android-arm64.tar.gz` | All prebuilt CLI apps in one archive |
| `<app>` (e.g. `bgrep`, `bfd`, `bjq`) | Individual CLI apps if you only want one |
| `SHA256SUMS.txt` | Checksums verified automatically by `install.sh` |

---

## How It Works

Official Linux builds of Blood target glibc and fail their self-hash check when launched through `glibc-runner` ([`anomalyco/blood#6643`](https://github.com/anomalyco/blood/issues/6643)).

Rather than maintaining a fork of Blood, [`.github/workflows/build-android.yml`](.github/workflows/build-android.yml) compiles unmodified upstream releases with the Android NDK (API 28) and links a small C compatibility shim ([`android-api28-compat.c`](android-api28-compat.c)) to smooth over four Android/Termux differences:

| Difference | What the shim does |
|---|---|
| `/tmp` paths | Redirects `/tmp` to Termux's `$TMPDIR` |
| `/data` access | Falls back from `O_RDONLY` to `O_PATH` when Android blocks listing a parent directory |
| `faccessat` flags | Retries with `flags = 0` when Android rejects `AT_EACCESS` or `AT_SYMLINK_NOFOLLOW` |
| Missing API 28 symbols | Forwards `copy_file_range` and `memfd_create` to Linux syscalls; stubs `getloadavg` and `dlinfo` |

`install.sh` then seals `std-store/` once locally on your phone so its fingerprint matches your `blood-android-arm64` binary.

---

## Builds & Maintenance

- **Daily schedule:** checks every day at `06:00 UTC` and builds automatically when a new `anomalyco/blood` release is available.
- **Manual run:** open **Actions → Build Blood for Android/Termux → Run workflow** and enter `latest` or a specific tag (for example `v0.0.25`).
- **Installer overrides:** `install.sh` honors `BLOOD_HOME`, `BLOOD_BIN_DIR`, `BLOOD_JOBS`, and `BLOOD_TERMUX_REPO`.

---

## License & Credits

- This repository's scripts and `android-api28-compat.c` are under the [MIT License](LICENSE).
- Blood itself is built unmodified from [`anomalyco/blood`](https://github.com/anomalyco/blood) and remains under its upstream license (included inside `blood-extras-*.tar.gz`).
