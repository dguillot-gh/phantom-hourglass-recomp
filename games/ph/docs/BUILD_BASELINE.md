# Generated-game compilation baseline

This is a **single-run reference**, not a speedup claim or a complete first build. Unity is OFF.
PR 1 unifies build orchestration; Unity/cache performance optimizations remain follow-up work.

## Environment

- Apple M1 Pro, 10 logical CPUs, 32 GiB RAM, macOS 27.0.1 arm64.
- Apple Clang 21.0.0, CMake 4.5.1, Ninja; measured source commit `2c00063`.
- RelWithDebInfo, effective game optimization `-O1`, four parallel compiler processes.
- Locally supplied European ROM; 65 generated C files (79,862,276 bytes).
- Direct `/usr/bin/cc`, no launcher; `CCACHE_DISABLE=1`, `SCCACHE_DISABLE=1`.

| Metric | Value |
| --- | ---: |
| Compile 65 fresh game-module objects | 66.99 s |
| Link module | 0.14 s |
| Measured interval including overhead | 67.23 s |
| Largest individual compiler maximum RSS | 636.52 MiB |

Memory is the maximum of individual macOS `time -l` values, **not summed concurrent RSS or peak system memory**.
A 32-GiB host does not validate 16-GiB machines. A single run cannot establish an improvement.

## Reproduction

Configure a macOS/Ninja game build with your own ROM and complete `ph_generate` first.
The helper reads actual `ph_game` commands, retains compiler flags, and redirects object/dependency
files and the linked module to a NEW ignored directory. It does not clean normal build artifacts,
run the original post-link artifact stamp, touch saves, or alter installed packages.
The helper currently supports the 65-source macOS/Ninja target using direct `/usr/bin/cc`.

```sh
python3 tools/measure_game_build.py --build-dir build/macos-release-tests --output build/baseline-run-1 --jobs 4
```

Choose a new output directory for each run. **Outputs are ROM-derived: never commit, upload or attach them to a PR.**
Only source-independent aggregate values are published here.

Excluded: downloads, toolchain provisioning, configuration, ARM-to-C generation, runtime/dependency
compilation, installation and gameplay tests. Generated sources and dependencies already existed.
OS filesystem caches were not cleared. Full cold setup and warm compiler-cache rebuilds need separate measurements.

## Follow-up

Compare Unity OFF against opt-in batches 2 and 4 with identical flags, parallelism, ROM and cache policy.
Repeat runs, report variation and concurrent memory, then repeat packaging and smoke tests.
Do not enable Unity globally or infer Windows/Linux speedups from this macOS sample.
