# Csh++

A minimal Unix shell written in C++20 using POSIX process, pipe, and file-descriptor APIs directly (no `system()`, `execvp()`, or external shell libraries).

## Example Session

```text
$ echo "hello   world"
hello   world
$ echo hi | wc -c
       3
$ printf 'b\na\nc\n' | sort | head -n 1
a
$ cd /tmp | cat
$ pwd
/path/to/csh++
$ sleep 1 > /dev/null 2> /dev/null &
[bg] 4812
$ exit 42
```

## Supported Features

* **Builtins:** `exit [code]`, `echo [args...]`, `type <name...>`, `pwd`, and `cd [dir]` (supports `HOME`, `~`, and `~/...`).
* **External commands:** Direct paths (containing `/`) and `PATH` lookup via `execv()`.
* **Quoting & escapes:** Single quotes, double quotes, and backslash escaping.
* **Redirections:** `<`, `>`, `>>`, and explicit numeric FDs (`1>`, `1>>`, `2>`, `2>>`), applied left-to-right so later redirections override earlier ones.
* **Pipelines:** Multi-stage pipelines (`cmd1 | cmd2 | cmd3`), including builtins in any stage. Exit status tracks the last command in the pipeline.
* **Background execution (`&`):** Runs commands without blocking the prompt, prints `[bg] <pid>`, and redirects stage-0 `stdin` to `/dev/null` before explicit redirections run.

## Architecture

```text
Input Line -> Scanner -> Parser -> AST -> Expander -> Executor
```

* `include/` and `src/` separate tokenization (`token.h`, `scanner.h`), recursive-descent parsing (`parser.h`, `ast.h`), expansion (`expander.h`, `expander.cpp`), and POSIX execution (`executor.h`, `executor.cpp`).
* `src/main.cpp` drives the REPL loop, polls for finished background children before each prompt, and returns `executor.lastStatus()` on exit.

## Design Notes

* Standalone builtins run in the parent shell so `cd` and `exit` can mutate shell state; `dup()`/`dup2()` save and restore redirected FDs (using `-1` for originally closed FDs so they don't leak). Builtins inside pipelines or `&` fork instead.
* Background children are reaped by polling `waitpid(-1, &status, WNOHANG)` before each prompt rather than installing a `SIGCHLD` handler, avoiding async-signal-safety complexity in a minimal shell.


## Build & Run

Requires CMake, a C++20 or newer compiler, and a POSIX environment (built and tested on macOS Apple Silicon).

```bash
cmake -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
./build/csh++
```

## Testing

`tests/run_tests.py` uses only the Python 3 standard library (plus standard Unix tools like `sort`, `head`, `wc`, `cat`, `sleep`, and `ps`) and runs 29 end-to-end checks covering quoting, `echo`, `type`, `S_ISREG` directory skipping, `pwd`/`cd` isolation, `exit` wrapping and status propagation, redirections, builtin FD restoration, 3-stage pipelines, `/dev/null` stdin on `cat &`, and `WNOHANG` zombie reaping.

```bash
python3 tests/run_tests.py
```

## Known Limitations & Out of Scope

* **Multi-FD non-standard redirection bug:** In `runSingleBuiltin()`, redirecting a closed lower FD alongside an open higher FD (e.g., `echo hi 3> a 4> b`) lets `dup(4)` reuse slot `3`, which `applyRedirections()` then overwrites before restore.
* **Minor behavioral differences from bash:** `type` prints `<name>: not found` to `stdout` instead of `stderr`; `echo` does not support `-n` or `-e`; background jobs share the terminal's `stdout`/`stderr`, so output can interleave with the prompt.
* **Intentionally excluded:** Interactive line editing (`readline`/`termios`), history, tab autocompletion, full job control (`jobs`, `fg`, `bg`, process groups, `tcsetpgrp`, `SIGINT`/`SIGTSTP`), control operators (`&&`, `||`, `;`), subshells, `2>&1` FD duplication, `cd -`, `~user`, and updating `PWD`/`OLDPWD`.

## References

* [Crafting Interpreters](https://craftinginterpreters.com/) by Robert Nystrom — AST design and top-down parser structure.
* [EPITA 42sh — The Hitchhiker's Guide to the Shell](https://trove.assistants.epita.fr/docs/42sh/guide/prerequisites/) — shell architecture overview.
* [BashGuide (Greg's Wiki)](https://mywiki.wooledge.org/BashGuide) — Bash syntax, quoting, and redirection semantics.
* [Computer Systems: A Programmer's Perspective](https://csapp.cs.cmu.edu/) by Randal E. Bryant and David R. O'Hallaron — process control and Unix/POSIX APIs.
* [The Linux Programming Interface](https://man7.org/tlpi/) by Michael Kerrisk — Linux/POSIX system programming APIs.
