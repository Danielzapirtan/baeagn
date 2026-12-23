# Repository guidance

## Build and run

- Requirements: GCC, Bash, and the system math library. `jq`, `curl`, and `pgn-extract` are needed by the optional online-PGN scripts. There is no Make or project build system.
- Build the standard engine from the repository root:

  ```sh
  _ICCF=0 _NOEDIT=1 _CHESS960=0 sh bin/build.sh
  ```

  This writes the executable to `./baeagn`.
- Build the ICCF variant with:

  ```sh
  _ICCF=1 _NOEDIT=1 _CHESS960=0 sh bin/build.sh
  ```

- Run modes:

  ```sh
  ./baeagn analyze
  ./baeagn go
  ./baeagn go-uci
  ./baeagn eval
  ```

  `go-uci` runs GO mode and emits `BESTMOVE <uci>` after each completed search depth, for machine consumers. With no argument, the engine defaults to analysis mode.
- `start.fen` is the position input for FEN-based builds. Replace it before running; `_NOEDIT=2` is also useful for loading and saving FEN-based state.
- The workflow PGN path copies `pgn/<gamesymbol>.pgn` to `start.pgn`, builds the ICCF engine, and runs `./baeagn go`.

## Test and benchmark

- There is no unit-test suite, lint target, or automated test runner in the repository.
- A small manual smoke check is to build and run `eval` against a known FEN:

  ```sh
  cp start.fen /tmp/baeagn-start.fen
  _ICCF=0 _NOEDIT=2 _CHESS960=0 sh bin/build.sh
  ./baeagn eval
  ```

  Restore `start.fen` if it is intentionally changed during an engine run. `bin/test.sh` is not a test suite: it builds the ICCF variant, installs `baeagn` to `/usr/local/bin`, and starts it in the background.
- Run one of the manually dispatched benchmarks:

  ```sh
  bash batch.sh two-pass
  bash batch.sh legacy
  gh workflow run bench.yml
  gh workflow run pgn.yml
  ```

  `batch.sh` without an argument retains the legacy batch behavior. `two-pass` dispatches one workflow run per Chess.com game, capped at 20 per invocation. Its sequential jobs each use a 150 CPU-second limit and pass the first search's legal best move to the second job as a new FEN. Exit 137 is treated as a forced CPU-limit stop only if a completed best move was recorded. The workflow must be present on the default branch and the selected ref must be pushed. `legacy` explicitly selects the previous behavior. The other workflows install dependencies and run the engine with a process timeout. `bench.yml` is the Chess.com standard-engine benchmark; `pgn.yml` iterates named PGN files and records output under `anl/`.
- To smoke-check a one-off PGN, copy it to `start.pgn`, build `_NOEDIT=1`, and run `./baeagn go >anl/one.anl 2>&1`.

## Architecture

- `baeagn.c` is the standard, monolithic engine. It contains board representation, FEN/PGN loading, move generation, evaluation, search, and command dispatch.
- `ctpk.c` is the ICCF-oriented variant and is selected only by `bin/build.sh` when `_ICCF=1`. Keep changes that affect engine behavior in sync across both sources when they are intended to apply to both variants.
- `bin/build.sh` is the source of truth for compiler flags and compile-time configuration. It uses GCC `-O3 -march=native -w`, `-lm`, and defines `_ICCF`, `_CHESS960`, `_NOEDIT`, and the selected `gamesymbol`.
- The runtime identifies input and output through relative files in the repository root: `start.fen`, `start.pgn`, `pf`, `start.brd`, and `bpf/` or `brd/` data. Run engine commands from the repository root.
- Shell scripts and GitHub Actions provide benchmark orchestration, Chess.com polling, PGN conversion, and parallel runs. The PGN workflows derive each run's `gamesymbol` from `pgn/gamelist.txt`.

## Repository conventions

- Preserve compile-time behavior controlled by `_NOEDIT`, `_CHESS960`, `_ICCF`, and `gamesymbol`; defaults are incomplete in a few places, so prefer passing all build variables explicitly.
- `_NOEDIT` changes position loading in `analysis()`:
  - `1` parses `start.pgn` and writes `start.fen` from the PGN.
  - `2` parses `start.fen` and then saves the board.
  - `3` parses PGN and exits.
- The C sources use custom fixed integer types and board/move arrays (for example `BOARD`, `MOVE`, `TREE`, `_MAXINDEX`, `_MAXLEVEL`). Follow existing macros and typedef names when modifying search or move-generation code.
- The engine's board and move code is sensitive to coordinate indexing and side-to-move state. Change representations or indexing only with an explicit local test position and inspect output in `analyze`, `go`, or `eval`.
- PGN helpers expect the repository's package-style PGN layout; `bin/sandfpgn.py` expects uncommented games and five moves per line in some paths.
- Several automation scripts contain owner-specific account names, hard-coded paths, or GitHub workflow names. Review `bin/dlpgn.sh`, `bin/batch.sh`, `bin/ibatch.sh`, `bin/cowg`, and `bin/cowf` before adapting or running them outside this repository setup.
