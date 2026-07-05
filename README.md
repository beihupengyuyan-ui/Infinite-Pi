# Infinite Pi

This project computes pi using the Chudnovsky algorithm with binary splitting.

## Features

- Computes pi using a given number of Chudnovsky terms
- Estimates the required number of terms for a requested number of decimal digits
- Uses Boost.Multiprecision for high-precision arithmetic
- Computes sqrt(pi) to the same number of digits
- Measures execution time

## Requirements

- C++20
- CMake
- Boost.Multiprecision

## Build

```bash
mkdir build
cd build
cmake ..
cmake --build .

## Improvement Task

This project implements two improvement features.

First, it supports digit estimation. The user can input a requested number of decimal digits, and the program estimates the required number of Chudnovsky terms automatically.

Second, it computes sqrt(pi) to the same number of digits as pi.

A benchmark mode is also included to measure the runtime of the Boost.Multiprecision implementation. The project description also mentions an optional comparison with an open-source C/GMP implementation, but the main implemented improvements in this submission are digit estimation and sqrt(pi).