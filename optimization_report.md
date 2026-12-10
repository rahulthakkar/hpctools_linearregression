# Part 2. Profiling and optimization

For this part, I will only target the gaussian elimination and ignore the gauss-jordan. I will also only try out the `-O3` and `-O3` with fast math like options for the native/host architecture using the GCC 12.3.0, ICC 2021.3.0 and ICX 2021.3.0 compilers. 

## Part 1 baseline for reference

These are the mean total times in milliseconds for Gaussian elimination from [the Part 1 benchmark report](benchmark_report.md). All six builds used `-march=native` to target the FT3 CPU. The GCC means are from three runs and the Intel means are from two.

| Compiler | Part 1 optimization flag | N=20,000, p=50 | N=50,000, p=300 | N=2,000, p=2,000 |
| --- | --- | ---: | ---: | ---: |
| GCC 12.3.0 | `-O3` | 124.34 | 10,722.03 | 10,675.27 |
| GCC 12.3.0 | `-Ofast` | 131.57 | 11,086.04 | 9,550.12 |
| ICC 2021.3.0 | `-O3` | 128.68 | 11,077.78 | 12,048.94 |
| ICC 2021.3.0 | `-Ofast` | 154.58 | 12,538.91 | 10,850.73 |
| ICX 2021.3.0 | `-O3` | 142.40 | 12,201.27 | 11,403.83 |
| ICX 2021.3.0 | `-Ofast` | 139.09 | 12,170.14 | 9,717.32 |

The table gives the Part 1 reference. To calculate Part 2 speedups, I will compare the original and optimized code with the same compiler, flags, and inputs.

## Find the operation that takes the most time

I started by checking which of the three main operations takes the most time. I used the baseline with 50,000 observations and 300 predictors for starter. The GCC build uses `-O3` for optimization and `-march=native` to target the FT3 CPU.

I ran the profile from the directory containing the baseline executable.

```bash
perf record ./baseline 50000 300 42 0
perf report
```

The saved profile output shows the breakdown by function.

```text
# To display the perf.data header info, please use --header/--header-only options.
#
#
# Total Lost Samples: 0
#
# Samples: 46K of event 'cycles:u'
# Event count (approx.): 32047687775
#
# Overhead  Command   Shared Object     Symbol                        
# ........  ........  ................  ..............................
#
    94.76%  baseline  baseline          [.] compute_XtX
     1.56%  baseline  baseline          [.] rng_gaussian
     0.39%  baseline  baseline          [.] compute_Xty
     0.37%  baseline  baseline          [.] generate_data
     0.17%  baseline  libm-2.31.so      [.] 0x00000000000773d5
     0.12%  baseline  libm-2.31.so      [.] 0x00000000000773d0
     0.06%  baseline  libm-2.31.so      [.] 0x000000000007730e
     0.06%  baseline  libm-2.31.so      [.] 0x000000000007ddeb
     0.06%  baseline  libm-2.31.so      [.] 0x000000000007dcd9
```

`compute_XtX` accounted for 94.76% of sampled cycles, making it the first function to inspect. The program's phase timings start after data generation, while the profile covers the whole run.

## Check cache behavior

The inner loop in `compute_XtX` reads down columns, so each step jumps 300 doubles in this case. I will check the cache counts before and after changing the loop order to read adjacent elements.

I checked the cache sizes and the overall cache counters.

```bash
lscpu -C

NAME ONE-SIZE ALL-SIZE WAYS TYPE        LEVEL  SETS PHY-LINE COHERENCY-SIZE
L1d       48K       3M   12 Data            1    64        1             64
L1i       32K       2M    8 Instruction     1    64        1             64
L2       1.3M      80M   20 Unified         2  1024        1             64
L3        48M      96M   12 Unified         3 65536        1             64
```


## First change: reorder the `XᵀX` loops

For the comparison, I counted loads and misses separately for L1 and L3. I compared both the number of misses and the miss rate because the total number of loads can change between versions. The saved baseline run missed in L1 on 84.37% of data loads. In the original loop order `i, j, k`, increasing `k` advances by 300 doubles, or 2,400 bytes. `lscpu -C` showed a 48 KiB L1 data cache and a 64-byte cache line. I tried putting `j` in the inner loop (`i, k, j`) so it reads adjacent values in each row. The value `X[k][i]` can then be reused for each update across that row.

I used these events to compare the two runs with 50,000 observations and 300 predictors.

```bash
perf stat -e cache-references,cache-misses,L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./baseline 50000 300 42 0
perf stat -e cache-references,cache-misses,L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./loop-order 50000 300 42 0
```

| Measure | Saved baseline run | Saved loop-order run |
| --- | ---: | ---: |
| Cache references | 4,468,324,723 | 372,100,466 |
| Cache misses | 413,660,010 | 166,032,055 |
| L1 data loads | 5,295,702,910 | 2,103,944,999 |
| L1 data load misses | 4,467,899,832 | 320,533,814 |
| L1 data load miss rate | 84.37% | 15.23% |
| L3 loads | 2,638,190,394 | 200,099,171 |
| L3 load misses | 338,837,597 | 108,057,519 |
| L3 load miss rate | 12.84% | 54.00% |
| `XᵀX` time (ms) | 10,849.70 | 1,548.11 |
| Total solution time (ms) | 10,901.87 | 1,599.85 |

The saved runs show 60% fewer L1 data loads and 93% fewer L1 data load misses after the change. About 92% fewer loads reached L3. The L3 miss rate went up because it was calculated over many fewer loads, while the actual number of L3 load misses fell by 68%. The `XᵀX` phase was about 7.0 times faster in these runs, and the total computation was about 6.8 times faster.

## Full comparison of the loop-order change

I rebuilt the baseline from Part 1 and measured both versions on FT3 with the same compiler, build flags, and inputs. Speedup is the baseline time divided by the loop-order time. There is a significant speedup in all settings. 

| Compiler | Mode | N | p | Baseline (ms) | Loop order (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 136.81 | 16.88 | 8.10x |
| GCC | `-O3` | 50,000 | 300 | 11,337.52 | 1,696.93 | 6.68x |
| GCC | `-O3` | 2,000 | 2,000 | 9,468.76 | 3,791.81 | 2.50x |
| GCC | `-O3` + fast math | 20,000 | 50 | 187.98 | 36.81 | 5.11x |
| GCC | `-O3` + fast math | 50,000 | 300 | 11,447.37 | 1,679.70 | 6.82x |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 8,106.75 | 2,936.56 | 2.76x |
| ICC | `-O3` | 20,000 | 50 | 136.39 | 16.10 | 8.47x |
| ICC | `-O3` | 50,000 | 300 | 11,393.07 | 1,695.31 | 6.72x |
| ICC | `-O3` | 2,000 | 2,000 | 8,865.98 | 3,611.90 | 2.45x |
| ICC | `-O3` + fast math | 20,000 | 50 | 137.27 | 17.24 | 7.96x |
| ICC | `-O3` + fast math | 50,000 | 300 | 11,643.09 | 1,700.62 | 6.85x |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 7,790.35 | 2,549.69 | 3.06x |
| ICX | `-O3` | 20,000 | 50 | 136.03 | 17.29 | 7.87x |
| ICX | `-O3` | 50,000 | 300 | 11,645.75 | 1,641.79 | 7.09x |
| ICX | `-O3` | 2,000 | 2,000 | 7,975.61 | 2,531.74 | 3.15x |
| ICX | `-O3` + fast math | 20,000 | 50 | 135.99 | 15.96 | 8.52x |
| ICX | `-O3` + fast math | 50,000 | 300 | 11,663.50 | 1,632.26 | 7.15x |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 7,931.39 | 2,512.96 | 3.16x |

## Second change: tile the observation loop

I grouped the observations into blocks of 16 so the same input rows can be reused across several output rows. With 300 predictors, one block of input takes 37.5 KiB, which fits in the 48 KiB L1 data cache. The inner loop still walks across adjacent columns.

For the GCC `-O3` build with 50,000 observations and 300 predictors, I compared the loop-order version and the tiled version using the same cache events.

```bash
perf stat -e L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./loop-order 50000 300 42 0
perf stat -e L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./tile-16 50000 300 42 0
```

| Measure | Loop order | 16-row tiles |
| --- | ---: | ---: |
| L1 data loads | 2,103,943,760 | 2,091,711,815 |
| L1 data load misses | 320,502,998 | 45,290,169 |
| L1 data load miss rate | 15.23% | 2.17% |
| L3 loads | 200,026,028 | 11,490,211 |
| L3 load misses | 107,469,707 | 2,704,214 |
| L3 load miss rate | 53.73% | 23.53% |
| `XᵀX` time (ms) | 1,548.00 | 454.35 |
| Total solution time (ms) | 1,599.96 | 506.73 |

The L1 load count stayed close to 2.1 billion, while L1 misses fell by about 86%. L3 misses fell from about 107 million to 2.7 million. In the separate timing runs, total time fell from 1.60 s to 0.51 s, a 3.16x speedup over the loop-order version.

The best tile size may depend on the shape of `X`. Wider input rows use more cache space here, while smaller tiles require more passes over the partial results. Another experiment could tile the indices `i` and `j` so a block of `XᵀX` can stay in cache while accumulating over `k`.

## Full comparison of the tiled version

I comapred loop-order change version and the 16-row tiled version on FT3 using the same build flags and inputs. Speedup is the loop-order time divided by the tiled time.

| Compiler | Mode | N | p | Loop order (ms) | Tiled (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 16.07 | 13.08 | 1.23x |
| GCC | `-O3` | 50,000 | 300 | 1,691.79 | 562.56 | 3.01x |
| GCC | `-O3` | 2,000 | 2,000 | 4,064.81 | 3,248.89 | 1.25x |
| GCC | `-O3` + fast math | 20,000 | 50 | 15.70 | 12.66 | 1.24x |
| GCC | `-O3` + fast math | 50,000 | 300 | 1,666.59 | 536.16 | 3.11x |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 2,915.40 | 2,442.52 | 1.19x |
| ICC | `-O3` | 20,000 | 50 | 16.23 | 13.16 | 1.23x |
| ICC | `-O3` | 50,000 | 300 | 1,708.16 | 548.94 | 3.11x |
| ICC | `-O3` | 2,000 | 2,000 | 3,560.38 | 2,926.11 | 1.22x |
| ICC | `-O3` + fast math | 20,000 | 50 | 17.26 | 12.43 | 1.39x |
| ICC | `-O3` + fast math | 50,000 | 300 | 1,681.89 | 596.07 | 2.82x |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 2,540.79 | 2,051.39 | 1.24x |
| ICX | `-O3` | 20,000 | 50 | 17.18 | 13.99 | 1.23x |
| ICX | `-O3` | 50,000 | 300 | 1,682.54 | 550.47 | 3.06x |
| ICX | `-O3` | 2,000 | 2,000 | 2,510.31 | 1,914.04 | 1.31x |
| ICX | `-O3` + fast math | 20,000 | 50 | 16.12 | 13.83 | 1.17x |
| ICX | `-O3` + fast math | 50,000 | 300 | 1,642.27 | 552.58 | 2.97x |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 2,543.96 | 1,900.65 | 1.34x |

Tiling improved total time in all 18 settings. The largest improvement was for 50,000 observations and 300 predictors problem, where it sped up the loop-order version by 2.82x to 3.11x. All runs met the `1e-5` coefficient tolerance.
