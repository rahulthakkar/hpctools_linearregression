# FT3 Benchmark Report

## Test setup

The benchmarks were run on FT3. GCC 10.1.0 was not available, so the GCC
results use `gcc/12.3.0`. The Intel runs use the `intel/2022.0.1` module, which
provides ICC 2021.3.0 and ICX 2021.3.0.

Each GCC value is the average of three runs, while each available ICC and ICX
value is the average of two runs. The tests use seed 42, zero added noise, and
a coefficient tolerance of `1e-5`. This makes the comparison with `beta_true`
a direct check of the numerical result.

The reported time is the total time for `X^T X`, `X^T y`, and the selected
solver. Allocation and data generation take place before the timer starts. The
`-O2`, `-O3`, and `-Ofast` builds include `-march=native`; the `-O0` build does
not.

## GCC 12.3.0 results

Average total execution time in milliseconds:

| Optimization | Solver | N=20,000, p=50 | N=50,000, p=300 | N=2,000, p=2,000 | Worst max error | Check |
|---|---|---:|---:|---:|---:|:---:|
| `-O0` | Gaussian elimination | 148.44 | 16,059.05 | 28,303.52 | 0.000001 | PASS |
| `-O0` | Gauss-Jordan | 149.81 | 16,273.31 | 33,708.47 | 0.000001 | PASS |
| `-O2 -march=native` | Gaussian elimination | 131.41 | 11,272.33 | 12,684.37 | 0.000001 | PASS |
| `-O2 -march=native` | Gauss-Jordan | 132.26 | 11,416.93 | 14,870.54 | 0.000001 | PASS |
| `-O3 -march=native` | Gaussian elimination | 124.34 | 10,722.03 | 10,675.27 | 0.000001 | PASS |
| `-O3 -march=native` | Gauss-Jordan | 120.49 | 10,807.99 | 11,763.03 | 0.000001 | PASS |
| `-Ofast -march=native` | Gaussian elimination | 131.57 | 11,086.04 | 9,550.12 | 0.000000 | PASS |
| `-Ofast -march=native` | Gauss-Jordan | 134.94 | 11,196.51 | 10,293.85 | 0.000000 | PASS |

All GCC runs produced coefficients within the `1e-5` tolerance. The largest
reported error was `0.000001`.

For the two configurations with large `N`, forming `X^T X` accounts for nearly
all of the execution time, so the choice of solver has little effect on the
total. With `N=2,000` and `p=2,000`, solving the system becomes a substantial
part of the run. Gaussian elimination is consistently faster than Gauss-Jordan
for that configuration.

## ICC 2021.3.0 results

Average total execution time in milliseconds:

| Optimization | Solver | N=20,000, p=50 | N=50,000, p=300 | N=2,000, p=2,000 | Worst max error | Check |
|---|---|---:|---:|---:|---:|:---:|
| `-O0` | Gaussian elimination | 162.82 | 15,967.26 | 28,597.61 | 0.000001 | PASS |
| `-O0` | Gauss-Jordan | 140.94 | 16,445.45 | 34,251.48 | 0.000001 | PASS |
| `-O2 -march=native` | Gaussian elimination | 126.36 | 10,830.97 | 10,987.90 | 0.000001 | PASS |
| `-O2 -march=native` | Gauss-Jordan | 122.69 | 11,743.39 | 12,925.53 | 0.000001 | PASS |
| `-O3 -march=native` | Gaussian elimination | 128.68 | 11,077.78 | 12,048.94 | 0.000001 | PASS |
| `-O3 -march=native` | Gauss-Jordan | 129.08 | 11,466.06 | 13,137.95 | 0.000001 | PASS |
| `-Ofast -march=native` | Gaussian elimination | 154.58 | 12,538.91 | 10,850.73 | 0.000001 | PASS |
| `-Ofast -march=native` | Gauss-Jordan | 154.75 | 12,196.74 | 11,330.21 | 0.000001 | PASS |

All completed ICC runs produced coefficients within the `1e-5` tolerance. The
largest reported error was `0.000001`.

## ICX 2021.3.0 results

Average total execution time in milliseconds:

| Optimization | Solver | N=20,000, p=50 | N=50,000, p=300 | N=2,000, p=2,000 | Worst max error | Check |
|---|---|---:|---:|---:|---:|:---:|
| `-O0` | Gaussian elimination | 168.99 | 16,324.01 | 27,684.60 | 0.000001 | PASS |
| `-O0` | Gauss-Jordan | 166.51 | 16,387.24 | 33,501.43 | 0.000001 | PASS |
| `-O2 -march=native` | Gaussian elimination | 134.85 | 11,433.64 | 12,197.77 | 0.000000 | PASS |
| `-O2 -march=native` | Gauss-Jordan | 128.63 | 10,872.96 | 12,182.41 | 0.000000 | PASS |
| `-O3 -march=native` | Gaussian elimination | 142.40 | 12,201.27 | 11,403.83 | 0.000000 | PASS |
| `-O3 -march=native` | Gauss-Jordan | 156.24 | 12,721.39 | 11,428.21 | 0.000000 | PASS |
| `-Ofast -march=native` | Gaussian elimination | 139.09 | 12,170.14 | 9,717.32 | 0.000000 | PASS |
| `-Ofast -march=native` | Gauss-Jordan | 149.49 | 12,138.02 | 10,531.38 | 0.000000 | PASS |

All completed ICX runs produced coefficients within the `1e-5` tolerance. The
largest reported error was `0.000001`.
