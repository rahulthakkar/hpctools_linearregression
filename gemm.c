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

  for (int i = 0; i < p ; ++i) {
    for (int j = i; j < p; ++j) {
      double acc = 0.0;
      for(int k = 0; k < N; ++k) {
        //XtX[i][j] is dot product between ith and jth col of X
        acc += X[k * p + i] * X[k * p + j];
      }
      XtX[i * p + j] = acc;
      XtX[j * p + i] = acc; // diagonal is written twice, but not too much overhead
    }
  }
}


// #include <stdio.h>
// int main() {
//   double X[16] = {1, -1, -1, -1, -1, 1, 1, 1, 1, 2, -1, 1, -1, -1, -1, -1};
//   double XtX[16] = {0};
//   compute_XtX(X, XtX, 4, 4);
//   for (int i = 0; i < 4 ; ++i) {
//     for (int j = 0; j < 4; ++j) {
//       printf("%f ", XtX[i * 4 + j]);
//     }
//     printf("\n");
//   }
//   return 0;
// }