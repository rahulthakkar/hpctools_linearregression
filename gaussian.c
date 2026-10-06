#include "gaussian.h"
#include <stdlib.h>
#include <math.h>
 
void swap_mat_rows(double* matrix, int row1, int row2, int num_cols) {
   for (int col = 0; col < num_cols; ++col) {
      double temp = matrix[row1 * (num_cols) + col];
      matrix[row1 * (num_cols) + col] = matrix[row2 * (num_cols) + col];
      matrix[row2 * (num_cols) + col] = temp;
   }
}

void forward_elimination(double* aug_mat, int p) {
   for (int col = 0; col < p; ++col) {
      double col_max = fabs(aug_mat[col * (p + 1) + col]); 
      int max_idx = col;
      for (int row = (col + 1); row < p; ++row) {
         double curr = fabs(aug_mat[row * (p + 1) + col]);
         if (curr > col_max) {
            col_max = curr;
            max_idx = row;
         }
      }

      // Skipping singular matrix handling for now

      swap_mat_rows(aug_mat, col, max_idx, (p + 1));

      double pivot_val = aug_mat[col * (p + 1) + col];
      for (int row = (col + 1); row < p; ++row) {
         double elem_val = aug_mat[row * (p + 1) + col];
         for(int j = col; j < (p + 1); ++j) {
            aug_mat[row * (p + 1) + j] -= (elem_val * aug_mat[col * (p + 1) + j] / pivot_val);  
         }
      }
   }
}

void back_substitution(double *beta, const double* aug_mat, int p) {
   for (int row = p-1; row >= 0; --row) {
      beta[row] = aug_mat[row * (p + 1) + p];
      for(int col = p-1; col > row; --col) {
         beta[row] -= aug_mat[row * (p + 1) + col] * beta[col];
      }
      beta[row] /= aug_mat[row * (p + 1) + row];
   }
}

/* -------------------------------------------------------------------------
 * gaussian_elimination_solve
 *
 * Solve the p x p system:
 *
 *   XtX * beta = Xty
 *
 * using Gaussian elimination with partial pivoting, followed by back
 * substitution:
 *
 *   1. Build an augmented p x (p+1) matrix [XtX | Xty] (work on a local
 *      copy — do not modify XtX/Xty in place, you may want to keep them
 *      for the report).
 *   2. Forward elimination: for each pivot column k = 0..p-1,
 *        a. partial pivoting: find the row r >= k with the largest
 *           absolute value in column k, and swap rows k and r if r != k
 *           (this avoids dividing by a very small/zero pivot).
 *        b. eliminate column k from all rows below k by subtracting an
 *           appropriate multiple of row k.
 *   3. Back substitution: once the augmented matrix is in upper
 *      triangular form, solve for beta[p-1], beta[p-2], ..., beta[0]
 *      from the bottom row upward.
 *
 * XtX  : p x p, row-major (read-only)
 * Xty  : p (right-hand side, read-only)
 * beta : p (output, caller-allocated)
 * ---------------------------------------------------------------------- */
void gaussian_elimination_solve(const double *XtX, const double *Xty,
                                double *beta, int p) {
   
   double* aug_mat = (double *) malloc(p * (p + 1) * sizeof(double));
   for (int i = 0; i < p; ++i) {
      for (int j =0; j < (p + 1); ++j) {
         if (j < p) {
            aug_mat[i * (p + 1) + j] = XtX[i * p + j];
         } else {
            aug_mat[i * (p + 1) + j] = Xty[i];
         }
      }
   } 

   forward_elimination(aug_mat, p);

   back_substitution(beta, aug_mat, p);

   free(aug_mat);
}
