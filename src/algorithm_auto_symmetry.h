
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <vector>

#include "algorithm_symmetry_group.h"
#include "matrix.h"
#include "tags.h"

namespace panda
{
   namespace algorithm
   {
      /// Automatically detects the affine / restricted-linear symmetry group acting on
      /// the rows of `input` (for either V-representation `tag::facet` or H-representation
      /// `tag::vertex`) without requiring user-supplied `Maps`.
      ///
      /// Uses the projective Gram-matrix invariant W = U (U^T U)^{-1} U^T of
      /// Bremner, Dutour Sikiric & Schürmann (2009) combined with 1-WL equitable
      /// partition backtracking, Sims coset pruning, and exact BigInteger linear-map
      /// certification.
      template <typename Integer, typename TagType>
      std::vector<Permutation> detectSymmetryGenerators(const Matrix<Integer>& input, TagType tag);

      /// Convenience wrapper returning the Schreier-Sims PermutationGroup on `input.size()` points.
      template <typename Integer, typename TagType>
      PermutationGroup detectSymmetryGroup(const Matrix<Integer>& input, TagType tag);
   }
}

#include "algorithm_auto_symmetry.eti"
