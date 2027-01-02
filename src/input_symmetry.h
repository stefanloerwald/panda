
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>
#include <istream>
#include <string>
#include <vector>

#include "algorithm_symmetry_group.h"

namespace panda
{
   namespace input
   {
      namespace implementation
      {
         /// Reads unvalidated symmetry lines from a VERTEX_PERMUTATIONS / SYMMETRIES section.
         std::vector<std::string> symmetryLines(std::istream&);

         /// Parses raw symmetry lines (0-based image lists, 1-based image lists, or
         /// 1-based disjoint cycle notation such as "(1,2)(3,4)") into bijective
         /// permutations on {0, ..., degree - 1}.
         std::vector<algorithm::Permutation> parseSymmetries(const std::vector<std::string>&,
                                                             std::size_t degree);

         /// Conjugates permutations on {0, ..., degree - 1} after rows are reordered
         /// such that sorted_rows[new_i] = old_rows[order[new_i]].
         void permuteSymmetriesForOrder(std::vector<algorithm::Permutation>&,
                                        const std::vector<std::size_t>& order);
      }
   }
}
