
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>
#include <vector>

#include "input_order.h"
#include "matrix.h"

namespace panda
{
   namespace algorithm
   {
      /// Computes a row permutation for the given matrix according to a static InputOrder.
      /// For InputOrder::Auto, computes the default ClusteredMode heuristic order.
      template <typename Integer>
      std::vector<std::size_t> computeInputOrder(const Matrix<Integer>&, InputOrder);

      /// Returns a new matrix with rows reordered according to the given permutation.
      template <typename Integer>
      Matrix<Integer> applyInputOrder(const Matrix<Integer>&, const std::vector<std::size_t>&);

      /// Reorders a matrix in place according to a static InputOrder.
      /// No-op for InputOrder::NoSorting and InputOrder::Auto.
      template <typename Integer>
      void sortMatrix(Matrix<Integer>&, InputOrder);
   }
}

#include "algorithm_input_order.eti"
