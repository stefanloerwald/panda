
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include "algorithm_classes.h"
#include "algorithm_map_operations.h"

using namespace panda;

int main()
try
{
   // 1. Unit pivot equation: MAP: x1 1-x0 x2 1, Equation: x0 + x1 + x2 = 3
   {
      Map map{{std::make_pair(1u, 1)}, {std::make_pair(3u, 1), std::make_pair(0u, -1)}, {std::make_pair(2u, 1)}, {std::make_pair(3u, 1)}};
      Maps maps{map};
      Equations<int> equations{{1, 1, 1, -3}};
      const auto nmaps = algorithm::normalize(maps, equations);
      ASSERT((nmaps[0] == Map{{}, {std::make_pair(1u, 1), std::make_pair(2u, 1), std::make_pair(3u, -2)}, {std::make_pair(2u, 1)}, {std::make_pair(3u, 1)}}), "Data mismatch.");
   }

   // 2. Negative and non-unit pivot equation (-2*x0 + x1 = 0 => x0 = x1 / 2) + leading zero-cancellation
   {
      // Integer map (x0, 2*x0 - x1) on subspace -2*x0 + x1 = 0 -> image of x1 cancels cleanly to 0!
      const Map map{{std::make_pair(0u, 1)}, {std::make_pair(0u, 2), std::make_pair(1u, -1)}, {std::make_pair(2u, 1)}};
      const Maps maps{map};
      const Equations<int> equations{{-2, 1, 0}};
      const auto nmaps = algorithm::normalize(maps, equations);
      ASSERT(nmaps[0][0].empty(), "Eliminated index image must be empty.");
      ASSERT(nmaps[0][1].empty(), "2*x0 - x1 modulo -2*x0 + x1 = 0 must cancel cleanly to 0 without underflow.");
      ASSERT((nmaps[0][2] == Image{std::make_pair(2u, 1)}), "Homogeneous coordinate must remain positive and GCD-reduced.");
   }

   // 3. Homogeneous 4D Hadamard symmetry map H_4 / 2 (involution preserving integer vertices)
   {
      const Map h4_half{
         {std::make_pair(0u, 1), std::make_pair(1u, 1), std::make_pair(2u, 1), std::make_pair(3u, 1)},
         {std::make_pair(0u, 1), std::make_pair(1u, -1), std::make_pair(2u, 1), std::make_pair(3u, -1)},
         {std::make_pair(0u, 1), std::make_pair(1u, 1), std::make_pair(2u, -1), std::make_pair(3u, -1)},
         {std::make_pair(0u, 1), std::make_pair(1u, -1), std::make_pair(2u, -1), std::make_pair(3u, 1)},
         {std::make_pair(4u, 2)}
      };
      const Maps maps{h4_half};
      // Vertex (2, 0, 0, 0, 1) -> (1, 1, 1, 1, 1) -> back to (2, 0, 0, 0, 1)
      const Row<int> v{2, 0, 0, 0, 1};
      const auto v_img = algorithm::apply(maps[0], v, tag::vertex{});
      ASSERT((v_img == Row<int>{1, 1, 1, 1, 1}), "Hadamard rational map on vertex failed.");
      const auto v_back = algorithm::apply(maps[0], v_img, tag::vertex{});
      ASSERT((v_back == v), "Hadamard rational map involution on vertex failed.");

      // Facet x0 <= 2 -> (1, 0, 0, 0, -2) pulls back to (x0+x1+x2+x3)/2 <= 2 <=> x0+x1+x2+x3 <= 4 -> (1, 1, 1, 1, -4)
      const Row<int> f{1, 0, 0, 0, -2};
      const auto f_img = algorithm::apply(maps[0], f, tag::facet{});
      ASSERT((f_img == Row<int>{1, 1, 1, 1, -4}), "Hadamard rational map on facet failed.");
      const auto f_back = algorithm::apply(maps[0], f_img, tag::facet{});
      ASSERT((f_back == f), "Hadamard rational map involution on facet failed.");

      const auto orbit = algorithm::getClass(f, maps, tag::facet{});
      ASSERT(orbit.size() == 2u, "Hadamard involution orbit must have size 2.");
   }
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

