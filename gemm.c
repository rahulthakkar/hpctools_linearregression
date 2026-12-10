#include "gemm.h"

/* -------------------------------------------------------------------------
 * compute_XtX
 *
 * Compute XtX = X^T * X, where:
 *   X   is N x p (row-major): X[k*p + j] is element (k,j)
 *   XtX is p x p (row-major, caller-allocated): XtX[i*p + j] is element (i,j)
 *
 *   XtX[i][j] = sum over k=0..N-1 of X[k][i] * X[k][j]
 *
 * i selects a row of X^T and XtX. j selects a column of X and XtX.
 * k runs through the shared dimension. Each k tile is reused across
 * all output rows.
 * ---------------------------------------------------------------------- */
void compute_XtX(const double X[restrict], double XtX[restrict], int N, int p) {
  const int tile_rows = 16;

  for (int i = 0; i < p; ++i) {
    for (int j = i; j < p; ++j) {
      XtX[i * p + j] = 0.0;
    }
  }

  for (int k_tile_start = 0; k_tile_start < N;) {
    int rows_in_tile = N - k_tile_start;
    if (rows_in_tile > tile_rows) {
      rows_in_tile = tile_rows;
    }
    const int k_tile_end = k_tile_start + rows_in_tile;

    for (int i = 0; i < p; ++i) {
      for (int k = k_tile_start; k < k_tile_end; ++k) {
        const double xi = X[k * p + i];
        for (int j = i; j < p; ++j) {
          XtX[i * p + j] += xi * X[k * p + j];
        }
      }
    }
    k_tile_start = k_tile_end;
  }

  for (int i = 0; i < p; ++i) {
    for (int j = i + 1; j < p; ++j) {
      XtX[j * p + i] = XtX[i * p + j];
    }
  }
}
