# Infinite Pi

This project computes pi using the Chudnovsky algorithm with binary splitting.

## Features

- Computes pi using a given number of Chudnovsky terms
- Estimates the required number of terms for a requested number of decimal digits
- Uses a custom `BigInt` class and a custom fixed-point `BigFloat` class for high-precision arithmetic
- Computes sqrt(pi) to the same number of digits
- Measures execution time

## Requirements

- C++20
- CMake

## Build

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

## Improvement Task

This project implements three improvement features.

First, it supports digit estimation. The user can input a requested number of decimal digits, and the program estimates the required number of Chudnovsky terms automatically.

Second, it computes sqrt(pi) to the same number of digits as pi.

A benchmark mode is also included to measure the runtime of the custom BigInt/BigFloat implementation. The project description also mentions an optional comparison with an open-source C/GMP implementation, but the main implemented improvements in this submission are digit estimation, sqrt(pi), and the custom numeric classes.

The advanced task is implemented directly in `main.cpp`: the program no longer depends on Boost.Multiprecision. `BigInt` stores signed integers in base 1,000,000,000 blocks and supports addition, subtraction, multiplication, division, comparison, powers of ten, and integer square root. `BigFloat` stores a fixed-point decimal value backed by `BigInt`; it is used for the final Chudnovsky result and for computing `sqrt(pi)`.
