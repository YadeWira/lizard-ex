# lizard-ex

**A maintained line of [Lizard]**: the compressor with very fast decompression. The same block and
frame formats, the same C API and the same `-10` … `-49` levels, lossless.

| Component | Status |
|---|---|
| CI | [![CI][ciBadge]][ciLink] |
| Latest release | [![release v2.3.3][relBadge]][relLink] |

```sh
lizard -29 file        # -> file.liz
lizard -d file.liz     # -> file
```

Lizard combines LZ4-style 16-bit codewords (`fastLZ4`) with 24-bit codewords (`LIZv1`), each
optionally Huffman-coded. The format, the API and the tuning are Lizard 2.1's, and this line does
not emit the offsets below 8 that Lizard 2.1's decoder copies wrong; since 2.2.2 the compressed
output is byte-identical release to release.

## What this line adds

- **A matrix that is actually run on every push.** Linux x86_64 (gcc, clang, `-Werror`,
  `-Wconversion`, ASan, UBSan), Linux i386, Linux arm64 on a native runner, Windows x86 and x86_64
  built with mingw-w64 and executed on a Windows runner, macOS arm64.
- **A portability guarantee that is checked, not assumed.** `make test-interop` requires every
  stream to decode with every build, and builds that share a pointer width to produce identical
  bytes.
- **Fuzzing.** `make test-fuzz` feeds arbitrary and corrupted bytes to the decoders under ASan and
  UBSan, whole, byte by byte and in chunks that follow the decoder's own hint. It found the read
  past the input in the LIZv1 literal copy (2.2.1) and in the stream length (2.3.1); a nightly
  15-minute run keeps it going.
- **Fixes for what the matrix and the fuzzers find**, listed in [`NEWS`](NEWS).
- **Release binaries** for six targets, reproducible from the tag, with `SHA256SUMS`, each checked
  with `tests/test_binary.sh` before it is attached.
- **A command line that does not destroy data**: a named input always gets its derived output name,
  `-t` writes nothing, and writing over the input (directly, through a symlink or a hard link) is
  refused even with `-f`.

## Compatibility

- The block format, the frame format, the API and the levels are Lizard 2.1's. **Every stream any
  version of this line wrote still decodes**, and a stream written here is readable by Lizard 2.1
  by construction — the formats are identical and this line does not emit the offsets below 8 that
  2.1 copies wrong. That direction is not exercised against an upstream 2.1 binary in CI; every
  build of this line is checked against every other with `make test-interop`.
- Since 2.2.2 the compressed output is byte-identical release to release. The 32-bit and 64-bit
  builds may differ at six levels — the match finder works on offsets, so the word size changes
  which matches it finds — but both decode everywhere.
- Damaged input makes the decoder return an error instead of reading or writing out of bounds. The
  frame checksum (XXH32) is on by default and detects corruption; `--no-frame-crc` removes it, and
  no checksum authenticates data.
- This line deliberately does not emit offsets below 8: they are legal and a 2.1 decoder copies
  them wrong, which would break the promise above. Details and limits:
  [Compatibility and format][wikiFormat].

## Install

Every [release][relLink] carries binaries for Linux (x86_64, i386, arm64), Windows (x64, x86) and
macOS (arm64), plus `SHA256SUMS`. There is no installer.

Download the archive you need and `SHA256SUMS` into the same directory:

```sh
sha256sum -c --ignore-missing SHA256SUMS     # shasum -a 256 -c --ignore-missing on macOS
tar xf lizard-ex-2.3.2-linux-x86_64.tar.gz
sudo install -m 755 lizard-ex-2.3.2-linux-x86_64/lizard /usr/local/bin/
```

Or build from source: `make` (C99 compiler; gcc, clang or mingw-w64). Archives, quarantine on macOS
and the exact contents: [Installing][wikiInstalling].

## Using lizard

| Command | What it does |
|---|---|
| `lizard a FILE...` | compress (alias of `-z`); `FILE` → `FILE.liz` |
| `lizard x FILE...` | decompress (alias of `-d`); `FILE.liz` → `FILE` |
| `lizard t FILE...` | decode and verify in memory; writes nothing |
| `lizard list FILE...` | one line per frame: sizes, checksum, block size |
| `lizard info FILE...` | describe any file; a foreign one exits 0 |
| `lizard bench FILE...` | benchmark compression and decompression |
| `lizard selftest` | internal round trips |
| `lizard --version`, `-V` | version, compiler and system |

Options: `-10` … `-49` levels, `-f`, `-c`/`--stdout`, `-o FILE`, `--output-dir=DIR`, `-m`, `-r`,
`-B#`/`-BD`, `--no-frame-crc`, `--content-size`, `--[no-]sparse`, `--verify`/`--no-verify`,
`--clean-temps`, `--no-sync`, `--max-output`/`--max-memory`, `--json` (for `list`/`info`), `--color`/`--progress`. A named input
always gets its derived name; use `-c` or `-` to pipe. Every command, switch and exit code:
[`doc/CLI.md`](doc/CLI.md) and [Using lizard][wikiUsing].

## Benchmarks

Measured with lizard-ex 2.3.0 on a single core of an **Intel Xeon E5-2697A v4 at 2.60 GHz**,
Ubuntu 24.04, gcc 14.2, on `silesia.tar` (211,957,760 bytes). Each tool ran its own in-memory
benchmark (`-b<level> -i2`), best of three runs. LZ4 is 1.10.0 and zstd is 1.5.7. 2.3.1 and 2.3.2
were decoder fixes: the output and the speeds are unchanged within noise.

| Compressor | Level | Size | Ratio (x) | Compression | Decompression |
|---|---|---|---|---|---|
| **lizard-ex** | `-10` | 103.4 MB | 2.050 | 445 MB/s | 2560 MB/s |
| **lizard-ex** | `-12` | 86.2 MB | 2.458 | 117 MB/s | 2458 MB/s |
| **lizard-ex** | `-16` | 79.4 MB | 2.671 | 42.8 MB/s | 2458 MB/s |
| **lizard-ex** | `-19` | 77.4 MB | 2.738 | 4.1 MB/s | 2413 MB/s |
| **lizard-ex** | `-20` | 96.9 MB | 2.187 | 326 MB/s | 1758 MB/s |
| **lizard-ex** | `-26` | 72.5 MB | 2.925 | 6.4 MB/s | 1529 MB/s |
| **lizard-ex** | `-30` | 85.8 MB | 2.471 | 329 MB/s | 1137 MB/s |
| **lizard-ex** | `-40` | 80.8 MB | 2.622 | 240 MB/s | 1049 MB/s |
| **lizard-ex** | `-49` | 60.7 MB | 3.490 | 1.9 MB/s | 1084 MB/s |
| lz4 | `-1` | 100.9 MB | 2.101 | 530 MB/s | 3314 MB/s |
| lz4 | `-3` | 81.3 MB | 2.606 | 77.0 MB/s | 3172 MB/s |
| lz4 | `-9` | 77.9 MB | 2.721 | 28.9 MB/s | 3182 MB/s |
| zstd | `-1` | 73.3 MB | 2.892 | 1057 MB/s | 947 MB/s |
| zstd | `-3` | 66.3 MB | 3.198 | 530 MB/s | 702 MB/s |
| zstd | `-9` | 59.2 MB | 3.581 | 176 MB/s | 528 MB/s |

LZ4 is faster on both sides at a slightly better ratio, zstd reaches a much better ratio while
decoding at half to a quarter of the speed, and Lizard sits in between: its decoder is the cheap
one, which is what it was built for. Ratio (x) is original size divided by compressed size. Method
and the rejected experiments: [Benchmarks][wikiBenchmarks].

## Library

```c
#include "lizard_compress.h"
#include "lizard_decompress.h"

int bound = Lizard_compressBound(srcSize);
int csize = Lizard_compress(src, dst, srcSize, bound, 29);
int dsize = Lizard_decompress_safe(dst, out, csize, outCapacity);   /* < 0 if damaged */
```

`Lizard_decompress_safe` never writes past `outCapacity` and returns a negative value on damaged
input. The block API, the frame API and the streaming/dictionary calls:
[Library API][wikiApi].

## Safety and robustness

- **Fuzzing and sanitizers.** The decoder harness runs under AddressSanitizer and
  UndefinedBehaviorSanitizer on every push for two minutes and every night for fifteen; the suite
  also runs under ASan/UBSan, valgrind and a poisoned-heap check.
- **Corrupt input.** The decoders return an error instead of reading out of bounds; `-t` decodes in
  memory and writes nothing. The frame checksum (XXH32) is on by default and catches corruption;
  streams written with `--no-frame-crc` can be damaged without being noticed.
- **No partial writes from a bad decode.** `-t` does not touch the filesystem, a failed decode
  removes its temporary, and the output is written to `DST.tmp.<pid>`, synced and renamed into
  place, so a kill during a write never leaves a truncated file under the final name. The tool
  refuses to write over its own input, and `a` verifies its own output against the source before
  renaming it (`--no-verify` turns that off).
- **What it does not do.** It does not repair damaged streams and does not authenticate data: the
  checksum detects accidental corruption, not tampering.
- **Reporting a bug.** Open an issue at <https://github.com/YadeWira/lizard-ex/issues> with the
  version, platform, compiler and the smallest input that reproduces it. See the [FAQ][wikiFaq].

## Building

```sh
make                       # lib/liblizard.{a,so} and programs/lizard
make test-fast             # bounded regression suite, a few minutes
make test-binary           # 260 command line checks on the built program
make test-fuzz             # decoder fuzzing (libFuzzer + ASan/UBSan), one minute
make windows               # Windows x64 lizard.exe with mingw-w64
```

`make test-interop` checks cross-build stream compatibility when the cross toolchains are present.
Toolchains, sanitizers and what each suite covers: [Building][wikiBuilding] and
[Testing][wikiTesting].

## License

Dual, as upstream: the files in `lib/` are BSD 2-Clause; all other files are GPLv2 unless a file
says otherwise. See [LICENSE](LICENSE).

[Lizard]: https://github.com/inikep/lizard
[ciBadge]: https://github.com/YadeWira/lizard-ex/actions/workflows/ci.yml/badge.svg "Continuous Integration"
[ciLink]: https://github.com/YadeWira/lizard-ex/actions/workflows/ci.yml
[relLink]: https://github.com/YadeWira/lizard-ex/releases/latest
[relBadge]: doc/badge-release.svg "Latest release"
[wikiApi]: https://github.com/YadeWira/lizard-ex/wiki/Library-API
[wikiBenchmarks]: https://github.com/YadeWira/lizard-ex/wiki/Benchmarks
[wikiBuilding]: https://github.com/YadeWira/lizard-ex/wiki/Building
[wikiFaq]: https://github.com/YadeWira/lizard-ex/wiki/FAQ
[wikiFormat]: https://github.com/YadeWira/lizard-ex/wiki/Compatibility-and-format
[wikiInstalling]: https://github.com/YadeWira/lizard-ex/wiki/Installing
[wikiLevels]: https://github.com/YadeWira/lizard-ex/wiki/Compression-levels
[wikiTesting]: https://github.com/YadeWira/lizard-ex/wiki/Testing
[wikiUsing]: https://github.com/YadeWira/lizard-ex/wiki/Using-lizard
