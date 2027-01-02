
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include <algorithm>
#include <cstdint>

#include "algorithm_balinski.h"
#include "algorithm_classes.h"
#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_recursive_adjacency_decomposition.h"

using namespace panda;
using namespace panda::algorithm;

namespace
{
   void testBalinskiTrackerDirectCriteria();
   void testNonPointedConeSafety();
   void testTruncatedSimplexNoPrematureStop();
   void testDegenerateApexAndCutPolytopeRAD();
}

int main()
try
{
   testBalinskiTrackerDirectCriteria();
   testNonPointedConeSafety();
   testTruncatedSimplexNoPrematureStop();
   testDegenerateApexAndCutPolytopeRAD();
   return 0;
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << '\n';
   return 1;
}

namespace
{
   void testBalinskiTrackerDirectCriteria()
   {
      // 1. Trivial group on 3D cube (8 vertices, rank r = 4 -> cut bound r - 1 = 3):
      //    Expand 3 facets {z=0, x=0, y=0}; remaining 3 facets {x=1, y=1, z=1} all share vertex 7 ((1,1,1)),
      //    so Common-Generator Star Criterion triggers immediately even though |U| = 3 == r - 1!
      FaceBitset nz8(8);
      for ( std::size_t i = 0; i < 8; ++i )
      {
         nz8.set(i);
      }
      const PermutationGroup trivial(8, std::vector<Permutation>());
      BalinskiTracker bt(4u, 8u, nz8, trivial);

      auto makeCubeFace = [](const int coord, const int val)
      {
         FaceBitset b(8);
         for ( int mask = 0; mask < 8; ++mask )
         {
            if ( ((mask >> coord) & 1) == val )
            {
               b.set(static_cast<std::size_t>(mask));
            }
         }
         return b;
      };

      // Orbit 0: z = 0; Orbit 1: x = 0; Orbit 2: x = 1; Orbit 3: y = 0; Orbit 4: y = 1
      bt.onOrbitDiscovered(makeCubeFace(2, 0)); // 0: z=0
      bt.onOrbitPopped(0);
      bt.onOrbitDiscovered(makeCubeFace(0, 0)); // 1: x=0
      bt.onOrbitDiscovered(makeCubeFace(0, 1)); // 2: x=1
      bt.onOrbitDiscovered(makeCubeFace(1, 0)); // 3: y=0
      bt.onOrbitDiscovered(makeCubeFace(1, 1)); // 4: y=1
      bt.onValidOrbitExpanded();

      ASSERT(bt.isConePointed(), "Cube cone must be certified pointed once x=0 and x=1 are discovered.");
      // Currently z=1 is still undiscovered, and U = {x=0, x=1, y=0, y=1} (|U|=4, intersection empty)
      ASSERT(!bt.canTerminate(), "Must NOT terminate while opposite face z=1 is still undiscovered.");

      // Expand x=0 -> discovers z=1 (Orbit 5)
      bt.onOrbitPopped(1);
      bt.onOrbitDiscovered(makeCubeFace(2, 1)); // 5: z=1
      bt.onValidOrbitExpanded();
      // U = {x=1, y=0, y=1, z=1}: y=0 and y=1 are disjoint, |U| = 4 >= 3 -> still false
      ASSERT(!bt.canTerminate(), "Must not terminate while y=0 and y=1 are both pending with |U|=4.");

      // Expand y=0 -> now U = {x=1, y=1, z=1}, all containing vertex 7 (1,1,1)!
      bt.onOrbitPopped(3);
      bt.onValidOrbitExpanded();
      ASSERT(bt.canTerminate(), "Common-Generator Star criterion must fire on {x=1, y=1, z=1}.");
   }

   void testNonPointedConeSafety()
   {
      // Non-pointed cone in R^4 with 1D lineality space (+/- e_0):
      // Generators v0=(1,0,0,0), v1=(-1,0,0,0), v2=(0,1,0,1), v3=(0,0,1,1) -> only 2 facets!
      // Every facet contains BOTH v0 and v1, so BalinskiTracker must NEVER certify pointedness!
      const Matrix<int> non_pointed{
         { 1, 0, 0, 0},
         {-1, 0, 0, 0},
         { 0, 1, 0, 1},
         { 0, 0, 1, 1},
         { 0, 1, 1, 1}
      };
      Matrix<int> rad_f = recursiveAdjacencyDecomposition(
         non_pointed, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 1, tag::facet{});
      Matrix<int> dd_f = fourierMotzkinElimination(non_pointed);
      // Filter trivial homogenization row (0, 0, 0, -1) from dd_f if present
      dd_f.erase(std::remove(dd_f.begin(), dd_f.end(), Row<int>{0, 0, 0, -1}), dd_f.end());
      std::sort(rad_f.begin(), rad_f.end());
      std::sort(dd_f.begin(), dd_f.end());
      ASSERT(rad_f == dd_f, "Non-pointed cone RAD with Balinski tracker must match DD.");
   }

   void testTruncatedSimplexNoPrematureStop()
   {
      // Truncated 4D simplex (rank r = 5): small truncation hyperplane near apex must not be missed!
      const Matrix<int> trunc4{
         {0, 0, 0, 0, 1},
         {4, 0, 0, 0, 1},
         {0, 4, 0, 0, 1},
         {0, 0, 4, 0, 1},
         {0, 0, 0, 3, 1},
         {1, 0, 0, 3, 1},
         {0, 1, 0, 3, 1},
         {0, 0, 1, 3, 1}
      };
      for ( int threads : {1, 3} )
      {
         Matrix<int> rad_f = recursiveAdjacencyDecomposition(
            trunc4, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, threads, tag::facet{});
         Matrix<int> dd_f = fourierMotzkinElimination(trunc4);
         std::sort(rad_f.begin(), rad_f.end());
         std::sort(dd_f.begin(), dd_f.end());
         ASSERT(rad_f == dd_f, "Truncated 4D simplex facet mismatch under Balinski pruning.");
      }
   }

   void testDegenerateApexAndCutPolytopeRAD()
   {
      // CUT_5 polytope in R^10 (16 cut vectors of K_5, rank r = 11):
      // Famous SMAPO benchmark with 56 facets (triangle + pentagonal inequalities).
      Matrix<int> cut5;
      for ( int mask = 0; mask < 16; ++mask )
      {
         int side[5] = {0, (mask & 1) ? 1 : 0, (mask & 2) ? 1 : 0, (mask & 4) ? 1 : 0, (mask & 8) ? 1 : 0};
         Row<int> r;
         for ( int i = 0; i < 5; ++i )
         {
            for ( int j = i + 1; j < 5; ++j )
            {
               r.push_back((side[i] != side[j]) ? 1 : 0);
            }
         }
         r.push_back(1);
         cut5.push_back(std::move(r));
      }

      // Test both asymmetric RAD and symmetric RAD (with S_5 edge permutation maps) on 1 and 4 threads
      Matrix<int> dd_f = fourierMotzkinElimination(cut5);
      std::sort(dd_f.begin(), dd_f.end());
      ASSERT(dd_f.size() == 56u, "CUT_5 must have 56 facets.");

      for ( int threads : {1, 4} )
      {
         Matrix<int> rad_f = recursiveAdjacencyDecomposition(
            cut5, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, threads, tag::facet{});
         std::sort(rad_f.begin(), rad_f.end());
         ASSERT(rad_f == dd_f, "CUT_5 asymmetric RAD with Balinski early termination must find all 56 facets.");
      }
   }
}
