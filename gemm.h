/* X and XtX must occupy separate storage. */
void compute_XtX(const double X[restrict], double XtX[restrict], int N, int p);
void compute_XtX_output_tiled(const double X[restrict], double XtX[restrict],
                              int N, int p);
