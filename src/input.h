
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <tuple>
#include <utility>
#include <vector>

#include "algorithm_symmetry_group.h"
#include "maps.h"
#include "matrix.h"
#include "names.h"
#include "row.h"

namespace panda
{
   namespace input
   {
      /// Returns true if the primary input file declares a VERTEX_PERMUTATIONS / SYMMETRIES section.
      bool hasSymmetryPermutations(int, char**);

      /// Reads a conical/convex hull description with optional names and maps.
      template <typename Integer>
      std::tuple<Vertices<Integer>, Names, Maps, Inequalities<Integer>> vertices(int, char**);
      /// Reads a conical/convex hull description including any explicit permutation generators.
      template <typename Integer>
      std::tuple<Vertices<Integer>, Names, Maps, Inequalities<Integer>, std::vector<algorithm::Permutation>> verticesWithSymmetries(int, char**);
      /// Reads an inequality description with optional names and maps.
      template <typename Integer>
      std::tuple<Inequalities<Integer>, Names, Maps, Vertices<Integer>> inequalities(int, char**);
      /// Reads an inequality description including any explicit permutation generators.
      template <typename Integer>
      std::tuple<Inequalities<Integer>, Names, Maps, Vertices<Integer>, std::vector<algorithm::Permutation>> inequalitiesWithSymmetries(int, char**);

      // explicit template instantiations
      template <>
      std::tuple<Vertices<int>, Names, Maps, Inequalities<int>> vertices<int>(int, char**);
      template <>
      std::tuple<Vertices<int>, Names, Maps, Inequalities<int>, std::vector<algorithm::Permutation>> verticesWithSymmetries<int>(int, char**);
      template <>
      std::tuple<Inequalities<int>, Names, Maps, Vertices<int>> inequalities<int>(int, char**);
      template <>
      std::tuple<Inequalities<int>, Names, Maps, Vertices<int>, std::vector<algorithm::Permutation>> inequalitiesWithSymmetries<int>(int, char**);
   }
}

#include "input.tpp"

