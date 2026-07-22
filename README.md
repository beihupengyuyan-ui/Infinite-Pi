# Infinite Pi

This project computes pi with the Chudnovsky algorithm and recursive binary
splitting. The arithmetic backend is a custom `BigInt` plus a fixed-point
`BigFloat`; Boost is not used to obtain pi.

## Requirement coverage

| Course requirement | Implementation |
|---|---|
| Chudnovsky algorithm | `binary_split()` builds the Chudnovsky P/Q/T products |
| One final series division | P/Q/T subtrees are combined recursively before `finish_chudnovsky_pi()` |
| Input term count k | Interactive mode 1 |
| Estimate terms from requested digits | Interactive mode 2 and `estimate_terms_for_digits()` |
| Compute sqrt(pi) to the same digits | Printed with every normal computation |
| Compare with `gmp-chudnovsky.c` | `BUILD_REFERENCE=ON` plus the `compare-gmp` target |
| Custom BigInt and BigFloat | Implemented in `main.cpp` |
| Parallel binary splitting | Worker-limited recursive `std::async` implementation |
| Speedup and scalability analysis | 1/2/4/8/16-thread median benchmark and measured analysis |

Precision is allocated from the requested digit count plus 20 guard digits.
There is no source-code constant limiting the program to 1079 decimal places;
the practical limit is the available time and memory. The standard demo and
benchmark remain at 1000 digits.

## Normal build and tests

Use a Release build for every reported timing:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The tests verify a known 50-digit prefix, a request above the former fixed
limit, and rejection of negative digit input.

The executable has an interactive menu. It also supports reproducible command
line use:

```bash
InfinitePi --compute 1000 8
InfinitePi --pi 1000 1
InfinitePi --scalability 1000 7
```

The final number is the worker limit. `--scalability` runs 1, 2, 4, 8, and 16
workers and reports median runtime, speedup `T1/Tp`, efficiency
`speedup/workers`, asynchronous task count, and an interpretation of the
measured result. Each configuration is repeated; a one-off Debug timing is not
used as performance evidence.

## Measured parallel scalability

Measured on 2026-07-22 with a Release build, 1000 decimal places, 72
Chudnovsky terms, 32 reported hardware threads, and five runs per configuration:

| Workers | Async tasks | Median (s) | Speedup | Efficiency |
|---:|---:|---:|---:|---:|
| 1 | 0 | 0.004167 | 1.000x | 100.0% |
| 2 | 1 | 0.004542 | 0.918x | 45.9% |
| 4 | 3 | 0.004403 | 0.946x | 23.7% |
| 8 | 7 | 0.005163 | 0.807x | 10.1% |
| 16 | 15 | 0.005690 | 0.732x | 4.6% |

For this small 1000-digit workload, no tested parallel configuration beats one
worker. The independent halves of the splitting tree can run concurrently, but
task launch, synchronization, allocation, memory traffic, and the serial final
division dominate. The falling efficiency demonstrates poor strong scaling at
this input size. Larger digit counts provide more work per task and can be
tested with, for example, `--scalability 5000 7`.

Timing depends on the machine, compiler, and current load, so rerun the command
and report the values from the submission machine.

## Automatic GMP reference comparison

The instructor-specified reference file is downloaded automatically only when
`BUILD_REFERENCE` is enabled. Do not copy a different implementation into the
repository.

For CLion with its MinGW toolchain, create a Release profile and use these CMake
options (adjust the vcpkg path if necessary). If the compiler is installed in a
path containing spaces, copy the MinGW directory to `$USERPROFILE/MinGW`; the
project automatically prefers that relocatable, no-space copy:

```text
-DBUILD_REFERENCE=ON
-DVCPKG_MANIFEST_FEATURES=reference
-DVCPKG_TARGET_TRIPLET=x64-mingw-dynamic-infinitepi
-DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
-DCMAKE_C_COMPILER=C:/Users/asus/MinGW/bin/gcc.exe
-DCMAKE_CXX_COMPILER=C:/Users/asus/MinGW/bin/g++.exe
```

Set the profile's build directory to a path without spaces, for example
`C:/Users/asus/CLionBuild/InfinitePi-GMP`. The project's own path contains a
space, so using an in-project vcpkg installation directory makes GMP's Unix
install script split the destination incorrectly.

Then reset the CMake cache/reload the project and build the `compare-gmp`
target. From a terminal the equivalent final command is:

```bash
cmake --build C:/Users/asus/CLionBuild/InfinitePi-GMP --config Release --target compare-gmp
```

This target performs all comparison steps automatically:

1. builds this project and the downloaded `gmp-chudnovsky.c`;
2. runs both at 100, 500, and 1000 digits;
3. performs one warm-up and five measured runs, then reports medians;
4. checks that the requested pi digits agree;
5. prints the GMP speedup and a cause analysis;
6. writes `gmp-comparison.csv` in the selected build directory.

The comparison runner uses CMake itself and does not require Python.

### Measured GMP comparison

Measured on 2026-07-22 in the same Release-GMP build. Each value is the median
of five runs after one warm-up:

| Decimal places | Custom BigInt (s) | GMP (s) | GMP speedup | Digits agree |
|---:|---:|---:|---:|:---:|
| 100 | 0.0157504 | 0.0116751 | 1.349x | yes |
| 500 | 0.0190089 | 0.0125567 | 1.513x | yes |
| 1000 | 0.0169147 | 0.0105366 | 1.605x | yes |

The timings include process startup, which is a substantial part of these
short runs; therefore the individual times are not expected to increase
monotonically. The speedup trend still shows GMP ahead at every tested size.
The exact data is also saved to `gmp-comparison.csv` by the build target.

For correctness, the reference is asked for ten guard digits and only the
requested prefix is compared. This matters because the custom output truncates
at the requested decimal place while `mpf_out_str` may round its last printed
digit. Without guard digits, the 500-place run differs only at its last digit
(`...912` versus rounded `...913`) even though both values are correct at their
stated precision.

GMP is expected to be faster because it uses tuned limb-level arithmetic and
advanced multiplication algorithms. This project's educational `BigInt` uses
schoolbook multiplication, general long division, and more temporary
allocations. Small tests also contain process-startup and timer noise, which is
why multiple Release runs and larger cases are more representative.

The dependency is declared by the `reference` feature in `vcpkg.json`; the
reference C source is placed in the build directory rather than the submitted
source tree. The project-defined MinGW triplet builds only Release GMP and does
not include the terminal's PATH in the package hash, so switching between CLion
and a terminal does not trigger a needless rebuild. Required MinGW runtime DLLs
are copied beside the executables automatically.
