
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "method_vertex_enumeration.h"

#include <cassert>

#include "input.h"
#include "input_method.h"
#include "method_adjacency_decomposition.h"
#include "method_double_description.h"
#include "method_recursive_adjacency_decomposition.h"
#include "sampling.h"

using namespace panda;

int panda::method::vertexEnumeration(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   auto method = input::method(argc, argv);
   if ( method == Method::AdjacencyDecomposition &&
        !input::hasExplicitMethod(argc, argv) &&
        (sampling::enabled(argc, argv) || input::hasSymmetryPermutations(argc, argv)) )
   {
      method = Method::RecursiveAdjacencyDecomposition;
   }
   constexpr auto mode = OperationMode::VertexEnumeration;
   switch ( method )
   {
      case Method::AdjacencyDecomposition:
      {
         return method::adjacencyDecomposition<mode>(argc, argv);
      }
      case Method::DoubleDescription:
      {
         return method::doubleDescription<mode>(argc, argv);
      }
      case Method::RecursiveAdjacencyDecomposition:
      {
         return method::recursiveAdjacencyDecomposition<mode>(argc, argv);
      }
      case Method::Auto:
      {
         return method::autoSelect<mode>(argc, argv);
      }
   }
   return 1;
}

