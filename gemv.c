/* -------------------------------------------------------------------------
 * compute_Xty
 *
 * Compute Xty = X^T * y, where:
 *   X   is N x p (row-major)
 *   y   is N     (vector)
 *   Xty is p     (output, caller-allocated)
 *
 *   Xty[i] = sum over k=0..N-1 of X[k][i] * y[k]
 * ---------------------------------------------------------------------- */
void compute_Xty(const double X[restrict], const double y[restrict],
                 double Xty[restrict], int N, int p) {
  if (p <= 0) {
    return;
  }

  for (int i = 0; i < p; ++i) {
    Xty[i] = 0.0;
  }

  for (int k = 0; k < N; ++k) {
    const double yk = y[k];
    for (int i = 0; i < p; ++i) {
      Xty[i] += X[k * p + i] * yk;
    }
  }
}
