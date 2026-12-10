/* ============================================================================
 * linreg.c
 *
 * Linear regression via the normal equations (XtX * beta = Xty)
 *
 * Sequential baseline skeleton
 *
 * Provided (DO NOT MODIFY):
 *   - generate_data()   : synthetic X, beta_true, y = X*beta_true + noise
 *   - check_solution()  : compares computed beta against beta_true
 *   - main()            : argument parsing, timing, orchestration
 *
 * TO BE IMPLEMENTED BY THE STUDENT (see "TODO" markers):
 *   - compute_XtX()                : XtX = X^T * X   (naive triple-nested loop)
 *   - compute_Xty()                : Xty = X^T * y   (naive double loop)
 *   - gaussian_elimination_solve() :
 *
 * Build (example):
 *   gcc -O0 -std=c11 -o linreg linreg_skeleton.c -lm
 *
 * Usage:
 *   ./linreg N p [seed] [noise_std] [solver]
 *   e.g. ./linreg 20000 50
 * ==========================================================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "rng.h"
#include "timer.h"
#include "gaussian.h"
#include "gemm.h"
#include "gemv.h"

/* -------------------------------------------------------------------------
 * generate_data (DO NOT MODIFY)
 *
 * Produces:
 *   X          : N x p, row-major, entries ~ N(0,1)
 *   beta_true  : p, entries ~ Uniform(-5, 5)
 *   y          : N,  y = X * beta_true + noise, noise ~ N(0, noise_std^2)
 *
 * All arrays are caller-allocated and use separate storage.
 * ---------------------------------------------------------------------- */
void generate_data(double *restrict X, double *restrict beta_true,
                   double *restrict y, int N, int p, double noise_std) {
  for (int j = 0; j < p; j++) {
    beta_true[j] = -5.0 + 10.0 * rng_uniform();
  }

  for (int i = 0; i < N; i++) {
    double pred = 0.0;
    for (int j = 0; j < p; j++) {
      double xij = rng_gaussian();
      X[i * p + j] = xij;
      pred += xij * beta_true[j];
    }
    y[i] = pred + noise_std * rng_gaussian();
  }
}

/* -------------------------------------------------------------------------
 * check_solution (DO NOT MODIFY)
 *
 * Reports the max-norm and RMS difference between the computed beta and
 * the ground-truth beta_true used to generate the data.
 * ---------------------------------------------------------------------- */
static void check_solution(const double *beta, const double *beta_true, int p) {
  double max_diff = 0.0, sum_sq = 0.0;

  for (int j = 0; j < p; j++) {
    double diff = fabs(beta[j] - beta_true[j]);
    if (diff > max_diff) max_diff = diff;
    sum_sq += diff * diff;
  }

  double rms = sqrt(sum_sq / p);
  printf("Max |beta - beta_true|: %.6f\n", max_diff);
  printf("RMS |beta - beta_true|: %.6f\n", rms);
}

/* -------------------------------------------------------------------------
 * main (DO NOT MODIFY, beyond adapting reporting/logging as needed)
 * ---------------------------------------------------------------------- */
int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "Usage: %s N p [seed] [noise_std] [solver]\n", argv[0]);
    return 1;
  }

  int N = atoi(argv[1]);
  int p = atoi(argv[2]);
  unsigned int seed = (argc > 3) ? (unsigned int)atoi(argv[3]) : 42u;
  double noise_std = (argc > 4) ? atof(argv[4]) : 0.5;
  const char *const solver = (argc > 5) ? argv[5] : "gaussian_elim";
  int use_gauss_jordan = strcmp(solver, "gauss_jordan") == 0;
  if (!use_gauss_jordan && strcmp(solver, "gaussian_elim") != 0) {
    fprintf(stderr, "Unknown solver: %s (expected gaussian_elim or gauss_jordan)\n", solver);
    return 1;
  }

  printf("Config: N=%d p=%d seed=%u noise_std=%.3f\n", N, p, seed, noise_std);

  rng_seed(seed);

  double *const X         = malloc((size_t)N * p * sizeof(double));
  double *const beta_true = malloc((size_t)p * sizeof(double));
  double *const y         = malloc((size_t)N * sizeof(double));
  double *const XtX       = malloc((size_t)p * p * sizeof(double));
  double *const Xty       = malloc((size_t)p * sizeof(double));
  double *const beta      = malloc((size_t)p * sizeof(double));

  if (!X || !beta_true || !y || !XtX || !Xty || !beta) {
    fprintf(stderr, "Allocation failed (try smaller N/p).\n");
    return 1;
  }

  generate_data(X, beta_true, y, N, p, noise_std);

  /* --- Timed region: only the compute kernels, not data generation --- */
  struct timespec t0, t1, t2, t3;

  timestamp(&t0);
  compute_XtX(X, XtX, N, p);
  timestamp(&t1);

  compute_Xty(X, y, Xty, N, p);
  timestamp(&t2);

  if (use_gauss_jordan) {
    gauss_jordan_solve(XtX, Xty, beta, p);
  } else {
    gaussian_elimination_solve(XtX, Xty, beta, p);
  }
  timestamp(&t3);

  check_solution(beta, beta_true, p);

  // Print times:
  printf("Time taken by compute XtX: %.2f ms\n", diff_milli(&t0, &t1));
  printf("Time taken by compute Xty: %.2f ms\n", diff_milli(&t1, &t2));
  printf("Time taken run the solver: %.2f ms\n", diff_milli(&t2, &t3));
  printf("Total solution time: %.2f ms\n", diff_milli(&t0, &t3));

  free(X);
  free(beta_true);
  free(y);
  free(XtX);
  free(Xty);
  free(beta);

  return 0;
}
