# lizard command line

`lizard` compresses and decompresses Lizard frames. It is zstd-style: options first, then the input
and (optionally) the output. The compressed format is described in
[lizard_Block_format.md](lizard_Block_format.md) and [lizard_Frame_format.md](lizard_Frame_format.md).

## Commands

| command | what it does |
|---|---|
| `lizard a FILE...` | compress (alias of `-z`) |
| `lizard x FILE...` | decompress (alias of `-d`) |
| `lizard t FILE...` | decode and verify in memory; writes nothing |
| `lizard list FILE...` | one line per frame: compressed size, original size if stored, content checksum, block size |
| `lizard info FILE...` | describe any file; a foreign file prints "not a lizard stream" and exits 0 |
| `lizard bench FILE...` | measure compression and decompression on this machine (the `-b` mode) |
| `lizard selftest` | block round trips at five levels and five sizes |
| `lizard --version`, `-V` | version, compiler and system |
| `lizard --help`, `-h` | usage; `lizard a --help` for one command |

The first bare argument equal to a command is the command. A file whose name is `a`, `x` or `t` is
passed as `./a` or after `--`.

Examples:

```sh
lizard a file                    # -> file.liz
lizard x file.liz                # -> file
lizard t file.liz                # verify, no output
lizard a -o out.liz file         # exact output path
lizard a --output-dir=dist file  # -> dist/file.liz
lizard list file.liz
lizard info --json file.liz
```

## Switches

| switch | meaning |
|---|---|
| `-10` … `-49` | compression level |
| `-z`, `-d`, `-t` | compress, decompress, test (same as `a`, `x`, `t`) |
| `-o FILE` | exact output path; the value is a separate argument (`-oFILE` is refused) |
| `--output-dir=DIR` | put the derived name inside DIR |
| `-f`, `--force` | overwrite an existing output |
| `--rm` | remove the source after a successful operation (never with `-t`) |
| `-c`, `--stdout` | write to stdout, even to a console |
| `-` | stdin as input, stdout as output |
| `-m`, `-r` | multiple files, and recursion |
| `-B1` … `-B7`, `-BD` | block size and linked blocks |
| `--no-frame-crc`, `--content-size`, `--[no-]sparse` | frame and file options |
| `--no-verify` | do not re-read a compressed file before renaming it |
| `--no-sync`, `--sync` | skip (or force) the fsyncs |
| `--clean-temps` | remove old `*.tmp.<pid>` files in the output directory |
| `--max-output=SIZE`, `--max-memory=SIZE` | refuse to decode more than SIZE (K/M/G) |
| `--json` | `list` and `info`: one JSON object per line |
| `--color=auto\|always\|never`, `--no-color` | color of error messages |
| `--progress=auto\|always\|never`, `--no-progress` | the `\r` progress lines |
| `-v`, `-q`, `-qq`, `-V`, `-h`, `-H` | verbosity, version, help |

Values take `=` or a space; the new options refuse a glued value. Upstream flags keep their
syntax (`-19`, `-B4D`, `-m`).

## Output names

- `a FILE` writes `FILE.liz`; `x FILE.liz` writes `FILE`.
- `a FILE OUT` and `x FILE OUT` write `OUT`; `-o OUT` does the same and also works when the input
  is stdin.
- `--output-dir=DIR` puts the derived base name inside DIR.
- `-o` and `--output-dir` cannot be combined with each other or with `-m`.
- Writing over the input is refused even with `-f`, and also through a symbolic or hard link
  (same device and inode on POSIX, file ID on Windows).

## stdin, stdout and pipes

With no input name, or with `-`, the input is stdin. With no output name and a stdin input, the
output is stdout. A named input always gets its derived name; use `-c`, `--stdout` or a second
positional name to write to stdout. There are no durable writes on a pipe. `SIGPIPE` ends the
process with status 141 where the system delivers it.

```sh
tar -cf - dir | lizard -19 > dir.tar.liz
lizard -d < dir.tar.liz | tar -xf -
```

## Exit status

| status | meaning |
|---|---|
| 0 | success |
| 1 | one or more files failed |
| 2 | usage error |
| 3 | reserved for an internal bug; not used today |
| 44 | unrecognized header, including an empty input |
| 66 | decompression error, including a checksum mismatch |
| 30 | read error (for example a directory as input) |
| 141 | SIGPIPE (output pipe closed), where the system reports it |

The numeric codes 44, 66 and 30 are the historical Lizard ones and stay for scripts; the new
commands use 0/1/2/3. With `-m`, a run continues after a failure and exits 1 at the end.

## What `a`, `x` and `t` verify

- `a` compresses into `DST.tmp.<pid>`, decodes that temporary and compares it with the source
  before renaming it into place. `--no-verify` turns the comparison off. With stdin as input, or
  with `--stdout`, there is nothing to re-read: stdout says so once on stderr.
- `x` checks the frame's content checksum (XXH32) when the frame carries one; `--no-frame-crc`
  streams have no checksum, so only the decode is checked.
- `t` does the same as `x` and writes nothing; it also refuses an empty input.
- `--max-output=SIZE` (and `--max-memory=SIZE`, the same limit for the fixed-size decoder buffers)
  stops the decode before a block would take the output past SIZE; the run exits 1.

## Temporary files and interruption

The output is written to `DST.tmp.<pid>` in the destination directory, flushed, fsynced and
renamed into place (on Windows, `MoveFileEx` with `REPLACE_EXISTING` only with `-f`). A failed
decode removes the temporary; a process killed in the middle of a write leaves at most the
temporary, never a truncated file under the final name. `--clean-temps` removes old temporaries of
the destination directory (older than an hour, and on POSIX whose pid is gone). `--no-sync` skips
the file and directory fsyncs.

## Determinism and threads

The encoder is single-threaded; there is no thread-count option. For a given pointer width the
output does not depend on the compiler, the OS or the CPU, and since 2.2.2 it is byte-identical
release to release. 32-bit and 64-bit builds may differ at six levels (the match finder works on
offsets); every stream decodes everywhere.

## Presentation

Color and progress are automatic: they need a terminal on stderr, and `NO_COLOR` or `TERM=dumb`
turn the color off. On Windows the color needs a console with VT support (Windows 10 or later).
`--color` and `--progress` force one mode; `--json` turns the progress off. Messages go to stderr;
`list`/`info` data and error text go to stdout as noted. `-q` hides warnings, `-qq` also errors.

## Before a release

Run `testillo probar ./programs/lizard` and review every reported case; the checklist is in the
c-ex standard. The release binaries run `tests/test_binary.sh` on a Windows runner and are checked
on a real Windows 10 machine before the release is published.
