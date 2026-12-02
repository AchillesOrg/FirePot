<img src="assets/logo.svg" alt="FirePot logo" width="128" height="128" />

# FirePot

**FirePot** (`firepot`) is a fast, zero-dependency C++20 implementation of the FirePot systems & scripting language (`.fp`) designed for **Kiln OS**.

It compiles FirePot source code to a compact stack-based bytecode representation and executes it on a deterministic virtual machine, with a built-in disassembler, interactive REPL, and the signature Achilles **Explain Mode**.

## Features

- **Zero External Dependencies** — pure C++20 standard library, builds cleanly with `-Wall -Wextra -Wpedantic`.
- **Clean Systems Syntax** — inspired by C, Zig, and Lua:
  - `proc name(a, b) { ... }`, `var x = 10`, `const MAX = 100`, `record Service { name, port, active }`
  - Bitwise operations (`&`, `|`, `^`, `~`, `<<`, `>>`), hex literals (`0xFF`), binary literals (`0b1010`)
  - Types: `nil`, `bool`, `byte`, `int`, `float`, `string`, `list`, `record`, `proc`
  - Control flow: `if / else`, `while`, `for i in 0..n`, `for i in 0..=n`, `for item in list`, `break`, `continue`, `return`
- **Bytecode VM & Disassembler** — compiles AST to compact bytecode chunks with a human-readable disassembler (`firepot disasm`).
- **Achilles Explain Mode** — offline, deterministic line-by-line analysis (`firepot <file.fp> --explain` or `firepot explain <file.fp>`) detailing statement behavior, inferred types, storage/memory layout, bytecode instructions, and stack effects.
- **OS/Systems Stdlib** — `print`, `println`, `hex`, `bin`, `len`, `push`, `env`, `clock_ms`, `read_file`, `write_file`, `assert`, plus `byte`, `int`, `float`, `str`, `typeof`.

## Quick Install

```sh
curl -fsSL https://hub.mandrusia.tech/AchillesOrg/FirePot/raw/main/install.sh | sh
```

## Build & Test

```bash
make          # builds build/firepot
make test     # builds and runs build/test_firepot
make install  # installs to ~/.local/bin/firepot
make clean
```

## Usage

```bash
# Run a FirePot script
./build/firepot run examples/bitwise_registers.fp
./build/firepot examples/calculator.fp

# Disassemble bytecode
./build/firepot disasm examples/hello.fp

# Achilles Explain Mode
./build/firepot examples/kiln_service.fp --explain
./build/firepot explain examples/hello.fp

# Interactive REPL
./build/firepot repl
```

## Examples

- [`examples/hello.fp`](examples/hello.fp) — Basic `const`, `proc`, and `println`
- [`examples/bitwise_registers.fp`](examples/bitwise_registers.fp) — Hardware register bitmasks, shifts, `byte()`, `hex()`, and `bin()`
- [`examples/kiln_service.fp`](examples/kiln_service.fp) — Kiln OS service supervisor using `record`, lists, and `for ... in` loops
- [`examples/calculator.fp`](examples/calculator.fp) — Arithmetic, bitwise, power, and recursive factorial calculator

## License

MIT License — see [LICENSE](LICENSE).
