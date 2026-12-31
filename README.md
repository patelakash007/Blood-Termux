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
| `/tmp` paths | Redirects `/tmp` to Termux's cached `$TMPDIR` across file/directory syscalls (`open`/`openat`, `lstat`/`fstatat`, `mkdir`/`mkdirat`, `unlink`/`unlinkat`, `rmdir`, `rename`/`renameat`, `readlink`/`readlinkat`, `symlinkat`, `link`/`linkat`, `chdir`, `faccessat`) |
| `/data` access | Falls back from `O_RDONLY` to `O_PATH` when Android blocks listing a parent directory |
| `faccessat` flags | Strips `AT_EACCESS`/`0x200` first (preserving `AT_SYMLINK_NOFOLLOW` and other flags), then drops `AT_SYMLINK_NOFOLLOW` only if still rejected |
| Missing API 28 symbols | Resolves `copy_file_range`, `memfd_create`, and `getloadavg` through the device libc at startup, returning `ENOSYS` when absent; stubs `dlinfo` |

`install.sh` then seals `std-store/` once locally on your phone so its fingerprint matches your `blood-android-arm64` binary.

Releases stay draft until all assets and checksums upload successfully. The 6-hour schedule rebuilds draft or incomplete releases, and skips only completed releases. `python3 scripts/test-release.py` checks interruption and recovery offline (requires PyYAML and jq).

---

## Benchmarks (Tested on Termux)

All tests below were run directly on an Android (`arm64-v8a`) phone in Termux with **Blood `0.0.23`**, **Go `1.27.5`**, **Rust `1.100.1`**, and **Python `3.14`**. All implementations produced identical outputs on every workload.

### Build Time, Build RAM, and Binary Size (Pure Native Termux)

| App | Blood | Go | Rust |
|---|---|---|---|
| `hello` | 1.52s / 55.5 MB / **81.2 KB** | **0.42s** / **52 MB** / 1,728.3 KB | 0.65s / 115 MB / 520.8 KB |
| `bgrep` | **0.53s** / 56.8 MB / **136.0 KB** | 1.20s / **55 MB** / 1,728.3 KB | 2.98s / 133 MB / 536.0 KB |
| `agy5` | 6.87s / 161.9 MB / **159.6 KB** | **1.35s** / **55 MB** / 1,792.3 KB | 3.04s / 151 MB / 557.2 KB |

### `bgrep` — 50.0 MB / 602,200 Lines (5 runs, matching byte scanner)

| Language | Median | Best | Peak RAM | Binary Size |
|---|---:|---:|---:|---:|
| Rust (native) | **123.3 ms** | **87.6 ms** | 53.1 MB | 536.0 KB |
| Blood (native) | 135.5 ms | 111.0 ms | **53.0 MB** | **136.0 KB** |
| Go (native) | 153.9 ms | 130.1 ms | 55.4 MB | 1,728.3 KB |
| Python 3.14 *(baseline, 1 run)* | 29,949.4 ms | — | 60.6 MB | — |

### `agy5` — 297.6 MB / 300,000 CSV Rows + Sort + `p50`/`p95`/`p99` + 2 Maps (3 runs)

| Language | Median | Best | Throughput | Peak RAM | Binary Size |
|---|---:|---:|---:|---:|---:|
| Rust (native) | **1,020.3 ms** | **860.9 ms** | **291.7 MB/s** | 302.8 MB | 557.2 KB |
| Blood (native) | 1,263.9 ms | 1,133.7 ms | 235.5 MB/s | 514.8 MB* | **159.6 KB** |
| Go (native) | 3,099.0 ms* | 2,280.6 ms | 96.0 MB/s | 305.7 MB | 1,792.3 KB |
| Python 3.14 *(streaming, 1 run)* | 8,698.3 ms | — | 34.2 MB/s | 24.1 MB | — |

*\*On the native `agy5` run, Blood's peak RAM was higher than under `grun`/glibc (`301.1 MB`), and Go's median was slower than its earlier `1,650.0 ms` run due to GC/mobile scheduling variance. The Python `bgrep` baseline used the same manual byte loop (`623.6 ms` with built-in C shortcuts), and the Python `agy5` baseline streamed row-by-row with `csv.reader`.*

### Pure Native Termux vs. Earlier `PRoot` / `grun`

| Metric | `PRoot` / `grun` | Pure Native Termux | Change |
|---|---:|---:|---|
| `bgrep` build time (warm) | 6.58s | **0.53s** | 12.4× faster |
| `bgrep` build RAM | 181.5 MB | **56.8 MB** | 3.2× less RAM |
| `bgrep` runtime (50 MB) | 210.4 ms | **135.5 ms** | 35% faster |
| `hello` binary size | 130.1 KB | **81.2 KB** | 38% smaller |
| `bgrep` binary size | 194.2 KB | **136.0 KB** | 30% smaller |
| `agy5` binary size | 194.2 KB | **159.6 KB** | 18% smaller |

---

## Builds & Maintenance

- **6-hour schedule:** checks every 6 hours (`00:00, 06:00, 12:00, 18:00 UTC`) and builds automatically when a new `anomalyco/blood` release is available (skips in seconds if already built).
- **Manual run:** open **Actions → Build Blood for Android/Termux → Run workflow** and enter `latest` or a specific tag (for example `v0.0.25`).
- **Installer overrides:** `install.sh` honors `BLOOD_HOME`, `BLOOD_BIN_DIR`, `BLOOD_JOBS`, and `BLOOD_TERMUX_REPO`.

---

## License & Credits

- This repository's scripts and `android-api28-compat.c` are under the [MIT License](LICENSE).
- Blood itself is built unmodified from [`anomalyco/blood`](https://github.com/anomalyco/blood) and remains under its upstream license (included inside `blood-extras-*.tar.gz`).
