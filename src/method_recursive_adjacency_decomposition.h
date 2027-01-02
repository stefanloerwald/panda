
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include "operation_mode.h"

namespace panda
{
   namespace method
   {
      /// Facet or vertex enumeration with recursive adjacency decomposition.
      template <OperationMode>
      int recursiveAdjacencyDecomposition(int, char**);
      template <>
      int recursiveAdjacencyDecomposition<OperationMode::FacetEnumeration>(int, char**);
      template <>
      int recursiveAdjacencyDecomposition<OperationMode::VertexEnumeration>(int, char**);

      /// Automatically selects Double Description (for small / single-threaded asymmetric inputs)
      /// or Recursive Adjacency Decomposition (for symmetric / seeded / large parallel inputs).
      template <OperationMode>
      int autoSelect(int, char**);
      template <>
      int autoSelect<OperationMode::FacetEnumeration>(int, char**);
      template <>
      int autoSelect<OperationMode::VertexEnumeration>(int, char**);
   }
}
