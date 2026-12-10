/* -------------------------------------------------------------------------
 * compute_Xty
 *
 * Compute Xty = X^T * y, where:
 *   X   is N x p (row-major)
 *   y   is N     (vector)
 *   Xty is p     (output, caller-allocated)
 *
 *   Xty[i] = sum over j=0..N-1 of X[j][i] * y[j]
 * ---------------------------------------------------------------------- */
void compute_Xty(const double X[restrict], const double y[restrict],
                 double Xty[restrict], int N, int p) {

  for (int i = 0; i < p; ++i) {
    double acc = 0.0;
    for (int j = 0; j < N; ++j) {
      acc += X[j * p + i] * y[j];
    }   
    Xty[i] = acc;
  }
}
