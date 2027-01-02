
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include <set>

#include "algorithm_classes.h"
#include "algorithm_recursive_adjacency_decomposition.h"
#include "input_map.h"

#include <iostream>
#include <sstream>

#include "istream_peek_line.h"

using namespace panda;

namespace
{
   void single_valid();
   void rational_valid_and_invalid();
}

int main()
try
{
   single_valid();
   rational_valid_and_invalid();
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

namespace
{
   void single_valid()
   {
      Names names{"x0", "x1", "x2", "x3", "x4"};
      std::istringstream stream("MAPS\nx0 +x1 -x2+1 1-x3 +7+x4");
      const auto maps = input::implementation::maps(stream, names);
      ASSERT(maps.size() == 1, "");
      ASSERT((maps[0] == Map{Image{std::make_pair(0u, 1)},
                             Image{std::make_pair(1u, 1)},
                             Image{std::make_pair(2u, -1), std::make_pair(5u, 1)},
                             Image{std::make_pair(5u, 1), std::make_pair(3u, -1)},
                             Image{std::make_pair(5u, 7), std::make_pair(4u, 1)},
                             Image{std::make_pair(5u, 1)}}), "");
   }

   void rational_valid_and_invalid()
   {
      // GitHub Issue #1: rational combinations with common denominator (e.g. x/2+y/2 x/2-y/2)
      Names names2{"x", "y"};
      std::istringstream s1("Maps\nx/2+y/2 x/2-y/2");
      const auto m1 = input::implementation::maps(s1, names2);
      ASSERT(m1.size() == 1, "Expected 1 rational map.");
      ASSERT((m1[0] == Map{Image{std::make_pair(0u, 1), std::make_pair(1u, 1)},
                           Image{std::make_pair(0u, 1), std::make_pair(1u, -1)},
                           Image{std::make_pair(2u, 2)}}), "Rational x/2+y/2 map mismatch.");

      // Mixed prefix fractions and rational constants: 1/2x-3/4y+1/4 -2x/3+1/2
      std::istringstream s2("Maps\n1/2x-3/4y+1/4 -2x/3+1/2");
      const auto m2 = input::implementation::maps(s2, names2);
      ASSERT(m2.size() == 1, "Expected 1 mixed rational map.");
      // LCM(2, 4, 4, 3, 2) = 12
      ASSERT((m2[0] == Map{Image{std::make_pair(0u, 6), std::make_pair(1u, -9), std::make_pair(2u, 3)},
                           Image{std::make_pair(0u, -8), std::make_pair(2u, 6)},
                           Image{std::make_pair(2u, 12)}}), "Mixed rational map LCM mismatch.");

      // Reducible rational map 2x/2 y/1 and x/2+x/2 y -> both reduce back to unit homogeneous denominator 1
      std::istringstream s3("Maps\n2x/2 y\nx/2+x/2 y");
      const auto m3 = input::implementation::maps(s3, names2);
      ASSERT(m3.size() == 2, "Expected 2 reducible rational maps.");
      ASSERT((m3[0] == Map{Image{std::make_pair(0u, 1)},
                           Image{std::make_pair(1u, 1)},
                           Image{std::make_pair(2u, 1)}}), "Reducible rational map 2x/2 GCD reduction mismatch.");
      ASSERT((m3[1] == Map{Image{std::make_pair(0u, 1)},
                           Image{std::make_pair(1u, 1)},
                           Image{std::make_pair(2u, 1)}}), "Merged rational map x/2+x/2 GCD reduction mismatch.");

      // Division by zero must throw
      std::istringstream s_bad("Maps\nx/0 y");
      ASSERT_ANY_EXCEPTION(input::implementation::maps(s_bad, names2), "Division by zero in map must throw.");

      // End-to-end orbit & RAD check on rational orthogonal reflection (3x/5+4y/5, 4x/5-3y/5)
      std::istringstream s_oct("Maps\n3x/5+4y/5 4x/5-3y/5\n-x -y");
      const auto oct_maps = input::implementation::maps(s_oct, names2);
      const Matrix<int> oct_verts{
         {5, 0, 1}, {3, 4, 1}, {0, 5, 1}, {4, -3, 1},
         {-5, 0, 1}, {-3, -4, 1}, {0, -5, 1}, {-4, 3, 1}
      };
      const auto reduced_facets = algorithm::recursiveAdjacencyDecomposition(
         oct_verts, oct_maps, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 1, tag::facet{});
      ASSERT(reduced_facets.size() == 3u, "Inscribed octagon under reflection + inversion has 3 facet orbits (2+2+4).");
      std::set<Row<int>> expanded;
      for ( const auto& rep : reduced_facets )
      {
         const auto orbit = algorithm::getClass(rep, oct_maps, tag::facet{});
         expanded.insert(orbit.cbegin(), orbit.cend());
      }
      ASSERT(expanded.size() == 8u, "Orbit classes of rational-map octagon must expand to all 8 facets.");
   }
}

