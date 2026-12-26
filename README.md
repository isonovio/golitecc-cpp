# Golitecc in C++

## Usage

```
just build
just run program.golite
just test
```

- `just run` without arguments prints the options.
- The output is written next to the source file: LLVM IR as `.ll`, ARM64 assembly for Linux as `.s`.
- `just test` runs the programs in `test/benchmarks` with `lli`, which comes with LLVM.

## See also

- `report/report.typ`: architecture, design, and the output of every stage for an example program
- `style.md`: code style
- `../go-repo`: the original in Go, and the reference for how the compiler should behave
