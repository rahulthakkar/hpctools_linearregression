/* Xty must occupy storage separate from X and y. */
void compute_Xty(const double X[restrict], const double y[restrict],
                 double Xty[restrict], int N, int p);
