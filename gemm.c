#include "gemm.h"

/* -------------------------------------------------------------------------
 * compute_XtX
 *
 * Compute XtX = X^T * X, where:
 *   X   is N x p (row-major): X[i*p + j] is element (i,j)
 *   XtX is p x p (row-major, caller-allocated): XtX[a*p + b] is element (a,b)
 *
 *   XtX[a][b] = sum over i=0..N-1 of X[i][a] * X[i][b]
 *
 * Naive triple-nested loop. No blocking, no manual vectorization.
 * ---------------------------------------------------------------------- */
void compute_XtX(const double X[], double XtX[], int N, int p) {

  for (int i = 0; i < p; ++i) {
    for (int j = i; j < p; ++j) {
      XtX[i * p + j] = 0.0;
    }

    for (int k = 0; k < N; ++k) {
      const double xi = X[k * p + i];
      for (int j = i; j < p; ++j) {
        XtX[i * p + j] += xi * X[k * p + j];
      }
    }

    for (int j = i + 1; j < p; ++j) {
      XtX[j * p + i] = XtX[i * p + j];
    }
  }
}
