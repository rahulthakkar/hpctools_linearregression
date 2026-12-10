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

## Vector instructions in the tiled version

I used `perf annotate` to inspect `compute_XtX` in the tiled GCC `-O3` run with 50,000 observations and 300 predictors. This is the sampled part of the inner update. [Full annotation](vector-tiled.txt)

```text
         :            XtX[i * p + j] += xi * X[k * p + j];
    2.48 :   402520: vmulpd (%rsi,%rax,1),%ymm2,%ymm0
   39.03 :   402525: vaddpd (%rdi,%rax,1),%ymm0,%ymm0
    6.63 :   40252a: vmovupd %ymm0,(%rdi,%rax,1)
         :            for (int j = i; j < p; ++j) {
    1.13 :   40252f: add    $0x20,%rax
```

The sampled loop used 256-bit packed vectors. `vmulpd` and `vaddpd` operate on four doubles in a `ymm` register as separate multiply and add instructions. The loop advances by 32 bytes on each iteration.

I added `-mprefer-vector-width=512` to favor wider vectors and `-ffp-contract=fast` to allow a fused multiply-add. The new GCC profile shows a packed FMA on eight doubles in a `zmm` register, followed by a 64-byte step. [Full 512-bit FMA annotation](vector-512-fma.txt)

```text
         :            XtX[i * p + j] += xi * X[k * p + j];
   15.60 :   402948: vmovupd (%rcx,%rdi,1),%zmm0
   16.31 :   40294f: vfmadd213pd (%rsi,%rdi,1),%zmm2,%zmm0
   24.42 :   402956: vmovupd %zmm0,(%rsi,%rdi,1)
         :            for (int j = i; j < p; ++j) {
    0.04 :   40295d: add    $0x40,%rdi
```

## Compare the compiler flags

I rebuilt the same tiled source with the previous and new flags on FT3. I took one timing per version and setting. Speedup is the previous time divided by the time with the new flags.

| Compiler | New host and vector options | Fast-math build |
| --- | --- | --- |
| GCC | `-march=native -mprefer-vector-width=512 -ffp-contract=fast` | `-O3 -ffast-math` |
| ICC | `-xHost -qopt-zmm-usage=high` | `-Ofast` |
| ICX | `-xHost -mprefer-vector-width=512 -ffp-contract=fast` | `-Ofast` |

The plain builds use `-O3`. The plain ICX build also uses `-fp-model=precise`, since this ICX release enables fast math by default. The timings compare the flag sets as a whole.

| Compiler | Mode | N | p | Previous flags (ms) | New flags (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 12.51 | 18.46 | 0.68x |
| GCC | `-O3` | 50,000 | 300 | 562.32 | 873.16 | 0.64x |
| GCC | `-O3` | 2,000 | 2,000 | 3,256.69 | 3,668.39 | 0.89x |
| GCC | `-O3` + fast math | 20,000 | 50 | 11.94 | 18.37 | 0.65x |
| GCC | `-O3` + fast math | 50,000 | 300 | 545.25 | 869.65 | 0.63x |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 2,455.80 | 2,748.91 | 0.89x |
| ICC | `-O3` | 20,000 | 50 | 13.77 | 18.60 | 0.74x |
| ICC | `-O3` | 50,000 | 300 | 550.76 | 607.00 | 0.91x |
| ICC | `-O3` | 2,000 | 2,000 | 2,959.09 | 1,734.80 | 1.71x |
| ICC | `-O3` + fast math | 20,000 | 50 | 12.83 | 18.44 | 0.70x |
| ICC | `-O3` + fast math | 50,000 | 300 | 597.85 | 605.05 | 0.99x |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 1,912.19 | 1,902.01 | 1.01x |
| ICX | `-O3` | 20,000 | 50 | 13.86 | 13.77 | 1.01x |
| ICX | `-O3` | 50,000 | 300 | 552.47 | 712.57 | 0.78x |
| ICX | `-O3` | 2,000 | 2,000 | 1,900.56 | 5,575.06 | 0.34x |
| ICX | `-O3` + fast math | 20,000 | 50 | 13.01 | 14.51 | 0.90x |
| ICX | `-O3` + fast math | 50,000 | 300 | 551.19 | 729.13 | 0.76x |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 1,935.27 | 3,223.78 | 0.60x |

The new flags lowered total time in 3 of the 18 settings. The largest gain was plain ICC on the square case, where solver time fell from 2.06 s to 1.01 s. For plain GCC on the 50,000-observation case, the 512-bit FMA build increased `XᵀX` time from 509 ms to 818 ms. All runs met the `1e-5` coefficient tolerance.

I also tried enabling FMA alone (`-ffp-contract=fast` for GCC and ICX, `-fma` for ICC) and kept the original tiled flags because the gains were small and several runs took longer.

## Time spent in forward elimination

I used the tiled version with the previous flags check the times for different the solver phases. For the square matrix problem the total solver time is mainly spent on the forward elimination which mainly includes pivot selection and row swaps.

| Compiler | Mode | N | p | `XᵀX` | `Xᵀy` | Setup and cleanup | Forward elimination | Back substitution | Solver total | Total |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 9.61 | 2.66 | 0.014 | 0.052 | 0.001 | 0.07 | 12.33 |
| GCC | `-O3` | 50,000 | 300 | 505.01 | 47.14 | 0.336 | 6.695 | 0.055 | 7.09 | 559.25 |
| GCC | `-O3` | 2,000 | 2,000 | 1,202.98 | 8.97 | 7.217 | 2,029.255 | 3.020 | 2,039.49 | 3,251.44 |
| GCC | `-O3` + fast math | 20,000 | 50 | 10.30 | 2.49 | 0.015 | 0.019 | 0.001 | 0.04 | 12.83 |
| GCC | `-O3` + fast math | 50,000 | 300 | 489.21 | 45.37 | 0.337 | 3.469 | 0.055 | 3.86 | 538.44 |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 1,165.17 | 7.76 | 7.483 | 1,283.715 | 2.980 | 1,294.18 | 2,467.10 |
| ICC | `-O3` | 20,000 | 50 | 11.14 | 2.54 | 0.013 | 0.055 | 0.002 | 0.07 | 13.75 |
| ICC | `-O3` | 50,000 | 300 | 505.17 | 45.72 | 0.398 | 7.816 | 0.070 | 8.28 | 559.17 |
| ICC | `-O3` | 2,000 | 2,000 | 874.86 | 7.70 | 8.666 | 2,019.058 | 3.013 | 2,030.74 | 2,913.29 |
| ICC | `-O3` + fast math | 20,000 | 50 | 11.11 | 2.54 | 0.015 | 0.054 | 0.002 | 0.07 | 13.72 |
| ICC | `-O3` + fast math | 50,000 | 300 | 490.98 | 45.47 | 0.348 | 2.273 | 0.058 | 2.68 | 539.14 |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 873.01 | 7.82 | 7.529 | 1,002.510 | 2.997 | 1,013.04 | 1,893.87 |
| ICX | `-O3` | 20,000 | 50 | 10.84 | 2.53 | 0.015 | 0.021 | 0.002 | 0.04 | 13.41 |
| ICX | `-O3` | 50,000 | 300 | 504.78 | 47.05 | 0.374 | 2.252 | 0.056 | 2.68 | 554.52 |
| ICX | `-O3` | 2,000 | 2,000 | 888.03 | 7.65 | 8.969 | 1,006.884 | 3.009 | 1,018.86 | 1,914.54 |
| ICX | `-O3` + fast math | 20,000 | 50 | 10.99 | 2.51 | 0.019 | 0.022 | 0.002 | 0.04 | 13.54 |
| ICX | `-O3` + fast math | 50,000 | 300 | 503.33 | 47.39 | 0.375 | 2.258 | 0.058 | 2.69 | 553.41 |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 1,160.70 | 15.32 | 13.240 | 1,332.355 | 2.986 | 1,348.58 | 2,524.61 |

In the square case, the solver used 52% to 70% of the total time, and forward elimination used about 99% of solver time. The square case is the one to use when testing a change to forward elimination.

The original row update divides each product by the same pivot. Computing the row factor first would move the division outside the column loop and change where floating-point rounding occurs. The plain GCC and ICC builds contain packed division instructions (`vdivpd`) inside that loop. GCC with fast math moves a scalar division outside the column loop. This makes the plain builds useful for testing an explicit row factor.

## Third change: compute the factor once per row

The plain GCC profile showed a packed division in the repeating column update.

```text
           :            aug_mat[row * (p + 1) + j] -= (elem_val * aug_mat[col * (p + 1) + j] / pivot_val);
    0.05 :   401775: mov    0xa0(%rsp),%rbx
    3.00 :   40177d: vmovupd (%rdx,%rax,1),%ymm7
   12.45 :   401782: vmulpd (%rbx,%rax,1),%ymm5,%ymm1
    0.01 :   401787: mov    0x78(%rsp),%rbx
   11.58 :   40178c: vdivpd %ymm6,%ymm1,%ymm1
   45.86 :   401790: vsubpd %ymm1,%ymm7,%ymm1
   13.29 :   401794: vmovupd %ymm1,(%rdx,%rax,1)
```

With fast math, GCC placed a scalar division outside the column loop and used a fused multiply-subtract in the update. These are the two locations in that profile.

```text
    0.00 :   401524: vdivsd %xmm2,%xmm7,%xmm2
```
```text
           :            aug_mat[row * (p + 1) + j] -= (elem_val * aug_mat[col * (p + 1) + j] / pivot_val);
    0.00 :   401839: mov    0xa0(%rsp),%rbx
    0.57 :   401841: vmovupd (%rbx,%rax,1),%ymm6
    0.06 :   401846: mov    0x78(%rsp),%rbx
   68.48 :   40184b: vfnmadd213pd (%rdx,%rax,1),%ymm1,%ymm6
    8.27 :   401851: vmovupd %ymm6,(%rdx,%rax,1)
```

Since the compiler's choice depends on the build, I computed the factor once per target row by dividing its pivot-column entry by the pivot value. The existing column loop uses that factor for each update.

I timed each version once under the same 18 settings, with the same phase timers in both builds. Speedup is calculated from total solution time.

| Compiler | Mode | (N, p) | XtX | Xty | Setup and cleanup | Forward elimination | Back substitution | Solver total | Total | Speedup |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | (20,000, 50) | 9.59 to 10.95 | 2.64 to 2.54 | 0.013 to 0.013 | 0.052 to 0.055 | 0.001 to 0.001 | 0.07 to 0.07 | 12.30 to 13.56 | 0.91x |
| GCC | `-O3` | (50,000, 300) | 506.20 to 562.52 | 46.31 to 46.26 | 0.389 to 0.347 | 8.040 to 3.381 | 0.063 to 0.055 | 8.49 to 3.78 | 561.00 to 612.57 | 0.92x |
| GCC | `-O3` | (2,000, 2,000) | 1,211.28 to 1,227.44 | 7.94 to 7.90 | 7.068 to 7.501 | 2,040.466 to 1,298.422 | 4.096 to 3.023 | 2,051.63 to 1,308.95 | 3,270.84 to 2,544.28 | 1.29x |
| GCC | `-O3` + fast math | (20,000, 50) | 10.62 to 9.41 | 2.51 to 2.46 | 0.013 to 0.009 | 0.019 to 0.020 | 0.001 to 0.001 | 0.03 to 0.03 | 13.17 to 11.90 | 1.11x |
| GCC | `-O3` + fast math | (50,000, 300) | 491.48 to 650.04 | 45.24 to 44.62 | 0.366 to 0.340 | 4.858 to 3.493 | 0.055 to 0.055 | 5.28 to 3.89 | 542.00 to 698.55 | 0.78x |
| GCC | `-O3` + fast math | (2,000, 2,000) | 1,178.41 to 1,187.20 | 7.86 to 9.27 | 8.418 to 7.432 | 1,253.746 to 1,250.644 | 2.963 to 2.979 | 1,265.13 to 1,261.05 | 2,451.40 to 2,457.52 | 1.00x |
| ICC | `-O3` | (20,000, 50) | 11.36 to 10.11 | 2.55 to 2.47 | 0.015 to 0.013 | 0.058 to 0.053 | 0.002 to 0.002 | 0.07 to 0.07 | 13.99 to 12.65 | 1.11x |
| ICC | `-O3` | (50,000, 300) | 507.24 to 544.55 | 45.77 to 47.07 | 0.388 to 0.392 | 6.681 to 2.237 | 0.061 to 0.058 | 7.13 to 2.69 | 560.14 to 594.31 | 0.94x |
| ICC | `-O3` | (2,000, 2,000) | 904.33 to 891.93 | 7.61 to 7.78 | 8.969 to 7.122 | 2,053.876 to 1,005.819 | 3.002 to 3.000 | 2,065.85 to 1,015.94 | 2,977.79 to 1,915.64 | 1.55x |
| ICC | `-O3` + fast math | (20,000, 50) | 11.27 to 9.94 | 2.54 to 2.44 | 0.018 to 0.013 | 0.057 to 0.054 | 0.002 to 0.002 | 0.08 to 0.07 | 13.88 to 12.45 | 1.11x |
| ICC | `-O3` + fast math | (50,000, 300) | 493.55 to 497.84 | 45.71 to 47.04 | 0.382 to 0.388 | 2.240 to 2.285 | 0.058 to 0.058 | 2.68 to 2.73 | 541.93 to 547.61 | 0.99x |
| ICC | `-O3` + fast math | (2,000, 2,000) | 877.66 to 882.44 | 7.67 to 7.72 | 7.637 to 7.162 | 1,006.563 to 1,006.639 | 3.019 to 3.016 | 1,017.22 to 1,016.82 | 1,902.55 to 1,906.98 | 1.00x |
| ICX | `-O3` | (20,000, 50) | 11.69 to 11.46 | 2.52 to 2.48 | 0.015 to 0.014 | 0.022 to 0.022 | 0.001 to 0.002 | 0.04 to 0.04 | 14.24 to 13.98 | 1.02x |
| ICX | `-O3` | (50,000, 300) | 504.61 to 518.35 | 48.59 to 47.21 | 0.403 to 0.411 | 2.266 to 2.254 | 0.058 to 0.058 | 2.73 to 2.72 | 555.93 to 568.28 | 0.98x |
| ICX | `-O3` | (2,000, 2,000) | 889.95 to 889.41 | 7.49 to 8.87 | 7.239 to 7.834 | 1,005.585 to 1,000.206 | 2.988 to 2.980 | 1,015.81 to 1,011.02 | 1,913.25 to 1,909.29 | 1.00x |
| ICX | `-O3` + fast math | (20,000, 50) | 10.57 to 10.31 | 2.53 to 2.47 | 0.014 to 0.013 | 0.022 to 0.022 | 0.001 to 0.001 | 0.04 to 0.04 | 13.14 to 12.82 | 1.02x |
| ICX | `-O3` + fast math | (50,000, 300) | 507.17 to 504.70 | 48.69 to 48.57 | 0.362 to 0.366 | 2.251 to 2.248 | 0.056 to 0.058 | 2.67 to 2.67 | 558.53 to 555.94 | 1.00x |
| ICX | `-O3` + fast math | (2,000, 2,000) | 891.79 to 895.25 | 8.94 to 7.69 | 7.664 to 7.742 | 1,032.634 to 1,151.264 | 3.099 to 3.118 | 1,043.40 to 1,162.12 | 1,944.13 to 2,065.06 | 0.94x |

In the square case, plain GCC went from 2.04 s to 1.30 s in forward elimination, with a 1.29x total speedup. Plain ICC went from 2.05 s to 1.01 s in forward elimination, with a 1.55x total speedup. The other square builds showed mixed results. All runs passed the `1e-5` coefficient tolerance.

## Fourth change: reorder the `Xᵀy` loops

I moved the observation loop to the outside so the inner loop reads adjacent elements of each row of `X`. Each observation's `y[k]` is reused across predictors. The source still adds the observations in the same order for each output entry.

I timed each version once under the same 18 settings. Speedup is based on total solution time.

| Compiler | Mode | (N, p) | Xᵀy before to after (ms) | Total before (ms) | Total after (ms) | Speedup |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| GCC | `-O3` | (20,000, 50) | 2.69 to 0.28 | 11.88 | 10.28 | 1.16x |
| GCC | `-O3` | (50,000, 300) | 46.00 to 7.52 | 555.50 | 517.27 | 1.07x |
| GCC | `-O3` | (2,000, 2,000) | 7.96 to 2.14 | 2,489.38 | 2,475.57 | 1.01x |
| GCC | `-O3` + fast math | (20,000, 50) | 2.53 to 0.27 | 10.97 | 8.62 | 1.27x |
| GCC | `-O3` + fast math | (50,000, 300) | 44.19 to 8.36 | 527.54 | 490.36 | 1.08x |
| GCC | `-O3` + fast math | (2,000, 2,000) | 7.82 to 2.15 | 2,484.39 | 2,416.92 | 1.03x |
| ICC | `-O3` | (20,000, 50) | 0.36 to 0.28 | 8.58 | 7.26 | 1.18x |
| ICC | `-O3` | (50,000, 300) | 8.52 to 7.65 | 453.89 | 453.51 | 1.00x |
| ICC | `-O3` | (2,000, 2,000) | 3.13 to 3.17 | 1,850.45 | 1,860.05 | 0.99x |
| ICC | `-O3` + fast math | (20,000, 50) | 0.36 to 0.29 | 8.64 | 8.47 | 1.02x |
| ICC | `-O3` + fast math | (50,000, 300) | 7.74 to 8.50 | 456.94 | 456.98 | 1.00x |
| ICC | `-O3` + fast math | (2,000, 2,000) | 2.19 to 2.22 | 1,853.22 | 1,870.44 | 0.99x |
| ICX | `-O3` | (20,000, 50) | 2.51 to 0.31 | 12.62 | 10.35 | 1.22x |
| ICX | `-O3` | (50,000, 300) | 47.97 to 7.83 | 565.82 | 496.91 | 1.14x |
| ICX | `-O3` | (2,000, 2,000) | 7.79 to 3.35 | 2,074.68 | 1,894.38 | 1.10x |
| ICX | `-O3` + fast math | (20,000, 50) | 2.54 to 0.28 | 14.25 | 11.89 | 1.20x |
| ICX | `-O3` + fast math | (50,000, 300) | 46.76 to 8.89 | 574.97 | 503.77 | 1.14x |
| ICX | `-O3` + fast math | (2,000, 2,000) | 7.45 to 2.29 | 1,923.48 | 1,889.49 | 1.02x |

For 50,000 observations and 300 predictors, the `Xᵀy` speedup was 5.3x to 6.1x for GCC and ICX. ICC's original `Xᵀy` time stayed about the same. All runs passed the `1e-5` coefficient tolerance.

## Tile the output of `XᵀX`

I kept the 16-observation tiles and added 32×32 tiles over the rows and columns of `XᵀX`. The loop order is `i_tile, j_tile, k_tile, i, k, j`, so each output tile can stay in cache while accumulating across the observations. The inner `j` loop still visits adjacent entries, and the code computes the upper triangle before copying it to the lower triangle.

I checked the square case first with GCC `-O3 -march=native`. The previous version cycles through the whole upper triangle for each observation tile. 
```bash
perf stat -e L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./observation-tiles 2000 2000 42 0
perf stat -e L1-dcache-loads,L1-dcache-load-misses,LLC-loads,LLC-load-misses ./output-tiles 2000 2000 42 0
```

| Measure | Observation tiles | 32×32 output tiles |
| --- | ---: | ---: |
| L1 data loads | 4,940,491,645 | 5,486,854,187 |
| L1 data load misses | 854,848,390 | 394,893,729 |
| L1 data load miss rate | 17.30% | 7.20% |
| L3 loads | 38,822,156 | 55,690,057 |
| L3 load misses | 9,839,186 | 10,903,865 |
| L3 load miss rate | 25.34% | 19.58% |
| `XᵀX` time (ms) | 1,228.04 | 1,036.32 |
| Total solution time (ms) | 2,481.57 | 2,286.40 |

The cache counts cover the full process. L1 loads increased by 11% and L1 misses fell by about 54%. L3 loads grew faster than L3 misses, so the L3 miss rate fell while the miss count rose. In this run, `XᵀX` took about 16% less time and the total speedup was 1.09x.

I then timed each version once under the same 18 settings. Speedup is based on total solution time.

| Compiler | Mode | N | p | Observation tiles (ms) | Output tiles (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 9.48 | 12.53 | 0.76x |
| GCC | `-O3` | 50,000 | 300 | 513.64 | 781.66 | 0.66x |
| GCC | `-O3` | 2,000 | 2,000 | 2,527.82 | 2,313.23 | 1.09x |
| GCC | `-O3` + fast math | 20,000 | 50 | 9.85 | 11.30 | 0.87x |
| GCC | `-O3` + fast math | 50,000 | 300 | 493.69 | 756.49 | 0.65x |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 2,440.30 | 2,274.07 | 1.07x |
| ICC | `-O3` | 20,000 | 50 | 7.45 | 13.37 | 0.56x |
| ICC | `-O3` | 50,000 | 300 | 455.66 | 962.29 | 0.47x |
| ICC | `-O3` | 2,000 | 2,000 | 1,895.64 | 2,248.15 | 0.84x |
| ICC | `-O3` + fast math | 20,000 | 50 | 7.66 | 12.84 | 0.60x |
| ICC | `-O3` + fast math | 50,000 | 300 | 456.04 | 941.87 | 0.48x |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 1,884.00 | 2,510.97 | 0.75x |
| ICX | `-O3` | 20,000 | 50 | 10.57 | 13.71 | 0.77x |
| ICX | `-O3` | 50,000 | 300 | 501.87 | 977.58 | 0.51x |
| ICX | `-O3` | 2,000 | 2,000 | 1,964.93 | 2,349.27 | 0.84x |
| ICX | `-O3` + fast math | 20,000 | 50 | 11.37 | 16.03 | 0.71x |
| ICX | `-O3` + fast math | 50,000 | 300 | 507.91 | 1,033.87 | 0.49x |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 1,951.75 | 2,399.05 | 0.81x |

Output tiling improved the square case by 1.07x to 1.09x with GCC. The other 16 settings took longer.All runs met the `1e-5` coefficient tolerance.

I kept observation-only tiling as the default in `compute_XtX` and moved the 32×32 version into `compute_XtX_output_tiled` for comparison.

## Roofline comparison with Intel Advisor

I used Intel Advisor 2021.4 to profile the baseline from `main` (`9b12bc2`) and the final optimized solver (`73b889e`) on one FT3 core. For this comparison I used only ICC 2021.3.0 with `-O3 -march=native -no-prec-div -fp-model fast=2`. I used seed 42, zero added noise, and Gaussian elimination in all three cases.

For example, I collected the 50,000-observation case with these commands. I used separate Advisor projects for the two executables.

```bash
advisor --collect=roofline --project-dir=baseline-roofline -- ./baseline 50000 300 42 0
advisor --collect=roofline --project-dir=optimized-roofline -- ./optimized 50000 300 42 0
```

I used the data from both Advisor surveys to make one SVG per input size. Putting both runs on the same axes makes the comparison easier to read directly in the report. I kept Advisor's standalone HTML exports with the profiling results.

The x-axis is arithmetic intensity in FLOPs per byte at L1. The y-axis is achieved throughput in GFLOP/s. The roof shows the L1 bandwidth and double-precision vector FMA ceilings measured by Advisor for one thread in the optimized run. The `XtX` labels identify the hottest `XᵀX` loop in each build.

For 20,000 observations and 50 predictors, a single optimized solve was too short for Advisor to sample the `XᵀX` loop. I ran 32 solves per build inside that profile to collect enough samples.

| (N, p) | Baseline `XᵀX` (GFLOP/s) | Optimized `XᵀX` (GFLOP/s) | Baseline intensity (FLOP/byte at L1) | Optimized intensity (FLOP/byte at L1) |
| --- | ---: | ---: | ---: | ---: |
| (20,000, 50) | 0.393 | 13.600 | 0.125 | 0.083 |
| (50,000, 300) | 0.415 | 12.541 | 0.125 | 0.083 |
| (2,000, 2,000) | 1.241 | 10.005 | 0.125 | 0.083 |

The hottest `XᵀX` loop achieved higher throughput in all three cases. With 300 predictors it went from 0.415 to 12.541 GFLOP/s, about 30x. In the optimized square case, Advisor attributed 0.90 s of self time to the forward elimination update loop and 0.80 s to the hottest `XᵀX` loop. Once `XᵀX` is faster, the solver accounts for a larger share of the work in this case.

![ICC Roofline comparison for 20,000 observations and 50 predictors](roofline/icc-fast-n20000-p50.svg)

![ICC Roofline comparison for 50,000 observations and 300 predictors](roofline/icc-fast-n50000-p300.svg)

![ICC Roofline comparison for 2,000 observations and 2,000 predictors](roofline/icc-fast-n2000-p2000.svg)

## Final timing comparison

I rebuilt the baseline from `main` (`9b12bc2`) and the final optimized solver (`73b889e`) with the same compiler flags for each setting. All builds used `-O3 -march=native`. 

I timed each executable once per setting on one FT3 core with seed 42, zero added noise, and Gaussian elimination. The total solution time starts after input generation. Speedup is the baseline time divided by the optimized time. These timings come from runs without Advisor.

| Compiler | Mode | N | p | Baseline (ms) | Optimized (ms) | Speedup |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| GCC | `-O3` | 20,000 | 50 | 137.36 | 9.27 | 14.82x |
| GCC | `-O3` | 50,000 | 300 | 11,487.59 | 534.20 | 21.50x |
| GCC | `-O3` | 2,000 | 2,000 | 9,442.34 | 2,480.13 | 3.81x |
| GCC | `-O3` + fast math | 20,000 | 50 | 137.16 | 8.63 | 15.89x |
| GCC | `-O3` + fast math | 50,000 | 300 | 11,300.41 | 515.97 | 21.90x |
| GCC | `-O3` + fast math | 2,000 | 2,000 | 8,013.84 | 2,446.68 | 3.28x |
| ICC | `-O3` | 20,000 | 50 | 138.91 | 7.32 | 18.98x |
| ICC | `-O3` | 50,000 | 300 | 11,573.88 | 456.63 | 25.35x |
| ICC | `-O3` | 2,000 | 2,000 | 8,826.20 | 2,012.43 | 4.39x |
| ICC | `-O3` + fast math | 20,000 | 50 | 136.29 | 7.50 | 18.17x |
| ICC | `-O3` + fast math | 50,000 | 300 | 11,403.31 | 456.94 | 24.96x |
| ICC | `-O3` + fast math | 2,000 | 2,000 | 7,725.64 | 1,890.22 | 4.09x |
| ICX | `-O3` | 20,000 | 50 | 135.93 | 10.29 | 13.21x |
| ICX | `-O3` | 50,000 | 300 | 11,747.74 | 500.78 | 23.46x |
| ICX | `-O3` | 2,000 | 2,000 | 7,986.92 | 1,894.99 | 4.21x |
| ICX | `-O3` + fast math | 20,000 | 50 | 135.83 | 10.75 | 12.64x |
| ICX | `-O3` + fast math | 50,000 | 300 | 11,666.48 | 501.82 | 23.25x |
| ICX | `-O3` + fast math | 2,000 | 2,000 | 7,972.60 | 1,915.78 | 4.16x |

The speedup was 12.64x to 18.98x for 50 predictors, 21.50x to 25.35x for 300 predictors, and 3.28x to 4.39x for the square case. All 36 timed runs met the `1e-5` coefficient tolerance.
