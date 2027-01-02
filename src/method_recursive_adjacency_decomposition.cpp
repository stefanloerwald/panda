
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "method_recursive_adjacency_decomposition.h"

#include <cassert>
#include <exception>
#include <iostream>

#include "algorithm_matrix_operations.h"
#include "algorithm_recursive_adjacency_decomposition.h"
#include "algorithm_row_operations.h"
#include "application_name.h"
#include "concurrency.h"
#include "input.h"
#include "input_detection.h"
#include "integer_type_selection.h"

using namespace panda;

namespace
{
   /// Implementation of facet enumeration with recursive adjacency decomposition.
   template <typename Integer>
   struct FacetEnumerationRecursiveAdjacencyDecomposition
   {
      static int call(int, char**);
   };

   /// Implementation of vertex enumeration with recursive adjacency decomposition.
   template <typename Integer>
   struct VertexEnumerationRecursiveAdjacencyDecomposition
   {
      static int call(int, char**);
   };
}

template <>
int panda::method::recursiveAdjacencyDecomposition<OperationMode::FacetEnumeration>(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   std::cerr << project::application_acronym << " -- facet enumeration with recursive adjacency decomposition\n";
   return IntegerTypeSelector<FacetEnumerationRecursiveAdjacencyDecomposition>::select(argc, argv);
}

template <>
int panda::method::recursiveAdjacencyDecomposition<OperationMode::VertexEnumeration>(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   std::cerr << project::application_acronym << " -- vertex enumeration with recursive adjacency decomposition\n";
   return IntegerTypeSelector<VertexEnumerationRecursiveAdjacencyDecomposition>::select(argc, argv);
}

namespace
{
   template <typename Integer>
   int FacetEnumerationRecursiveAdjacencyDecomposition<Integer>::call(int argc, char** argv)
   try
   {
      assert( argc > 0 && argv != nullptr );
      auto data = input::vertices<Integer>(argc, argv);
      const auto& vertices = std::get<0>(data);
      const auto& names = std::get<1>(data);
      const auto& maps = std::get<2>(data);
      const auto& known_facets = std::get<3>(data);
      const auto threads = concurrency::numberOfThreads(argc, argv);
      const auto dd_order = (getInputOrder(argc, argv) == InputOrder::Auto)
         ? InputOrder::Auto
         : InputOrder::NoSorting;

      const auto equations = algorithm::extractEquations(vertices);
      if ( !equations.empty() )
      {
         std::cout << "Equations:\n";
         algorithm::prettyPrint(std::cout, equations, names, "=");
         std::cout << '\n';
      }

      if ( !maps.empty() )
      {
         std::cout << "Reduced ";
      }
      std::cout << "Inequalities:\n";
      std::cout.flush();

      algorithm::recursiveAdjacencyDecomposition(
         vertices,
         maps,
         known_facets,
         equations,
         dd_order,
         threads,
         tag::facet{},
         std::function<void(const Row<Integer>&)>([&names](const Row<Integer>& facet)
         {
            algorithm::prettyPrintln(std::cout, facet, names, "<=");
            std::cout.flush();
         }));
      return 0;
   }
   catch ( const std::exception& e )
   {
      std::cerr << "Exception caught: " << e.what() << '\n';
      return 1;
   }
   catch ( ... )
   {
      std::cerr << "Unknown exception caught in file " << __FILE__ << '\n';
      return 1;
   }

   template <typename Integer>
   int VertexEnumerationRecursiveAdjacencyDecomposition<Integer>::call(int argc, char** argv)
   try
   {
      assert( argc > 0 && argv != nullptr );
      auto data = input::inequalities<Integer>(argc, argv);
      const auto& inequalities = std::get<0>(data);
      const auto& maps = std::get<2>(data);
      const auto& known_vertices = std::get<3>(data);
      const auto threads = concurrency::numberOfThreads(argc, argv);
      const auto dd_order = (getInputOrder(argc, argv) == InputOrder::Auto)
         ? InputOrder::Auto
         : InputOrder::NoSorting;

      if ( !maps.empty() )
      {
         std::cout << "Reduced ";
      }
      std::cout << "Vertices / Rays:\n";
      std::cout.flush();

      algorithm::recursiveAdjacencyDecomposition(
         inequalities,
         maps,
         known_vertices,
         Equations<Integer>{},
         dd_order,
         threads,
         tag::vertex{},
         std::function<void(const Row<Integer>&)>([](const Row<Integer>& vertex)
         {
            std::cout << vertex << '\n';
            std::cout.flush();
         }));
      return 0;
   }
   catch ( const std::exception& e )
   {
      std::cerr << "Exception caught: " << e.what() << '\n';
      return 1;
   }
   catch ( ... )
   {
      std::cerr << "Unknown exception caught in file " << __FILE__ << '\n';
      return 1;
   }
}
