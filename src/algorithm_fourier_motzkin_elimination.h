
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>
#include <tuple>
#include <vector>

#include "input_order.h"
#include "matrix.h"
#include "row.h"

namespace panda
{
   namespace algorithm
   {
      /// Full Fourier-Motzkin elimination: For vertices/rays as input (homogenized),
      /// it returns the set of facets, for a set of inequalities, the set of
      /// extremal vertices/rays is returned. Uses fast automatic input ordering.
      template <typename Integer>
      Matrix<Integer> fourierMotzkinElimination(Matrix<Integer>);
      /// Full Fourier-Motzkin elimination using the specified InputOrder.
      template <typename Integer>
      Matrix<Integer> fourierMotzkinElimination(Matrix<Integer>, InputOrder);
      /// Quickly determines a good row permutation for Double Description using
      /// fast structural ordering and multi-round budgeted racing.
      template <typename Integer>
      std::vector<std::size_t> determineGoodInputOrder(const Matrix<Integer>&);
      /// Heuristic using Fourier-Motzkin elimination to identify some facets.
      /// Output is guaranteed to contain only facets, but it is highly likely
      /// that it is not the complete set of facets.
      template <typename Integer>
      Matrix<Integer> fourierMotzkinEliminationHeuristic(Matrix<Integer>);
   }
}

#include "algorithm_fourier_motzkin_elimination.eti"

