
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include <algorithm>
#include <cstdint>

#include "algorithm_auto_symmetry.h"
#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_matrix_operations.h"
#include "algorithm_recursive_adjacency_decomposition.h"
#include "big_integer.h"
#include "safe_integer.h"

using namespace panda;
using namespace panda::algorithm;

namespace
{
   void testHypercubeAutomorphisms();
   void testNonOrthogonalAffineShearedPolytope();
   void testLowerDimensionalSimplexAndPermutahedron();
   void testMixedVerticesAndRays();
   void testHRepresentationSymmetries();
   void testAsymmetricPolytope();
   void testSafeAndBigIntegerTypes();
}

int main()
try
{
   testHypercubeAutomorphisms();
   testNonOrthogonalAffineShearedPolytope();
   testLowerDimensionalSimplexAndPermutahedron();
   testMixedVerticesAndRays();
   testHRepresentationSymmetries();
   testAsymmetricPolytope();
   testSafeAndBigIntegerTypes();
   return 0;
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << '\n';
   return 1;
}

namespace
{
   void testHypercubeAutomorphisms()
   {
      // 4D hypercube {0, 1}^4 (16 vertices): full hyperoctahedral group B_4 has order 2^4 * 4! = 384.
      Matrix<int> cube4;
      for ( int mask = 0; mask < 16; ++mask )
      {
         cube4.push_back(Row<int>{
            (mask & 1) ? 1 : 0,
            (mask & 2) ? 1 : 0,
            (mask & 4) ? 1 : 0,
            (mask & 8) ? 1 : 0,
            1
         });
      }
      const PermutationGroup g = detectSymmetryGroup(cube4, tag::facet{});
      ASSERT(g.order() == 384ULL, "Expected |Aut([0,1]^4)| == 384.");

      // Zero-config RAD (empty Maps) must solve modulo B_4 and expand back to all 8 facets!
      Matrix<int> rad_facets = recursiveAdjacencyDecomposition(
         cube4, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 2, tag::facet{});
      Matrix<int> dd_facets = fourierMotzkinElimination(cube4);
      std::sort(rad_facets.begin(), rad_facets.end());
      std::sort(dd_facets.begin(), dd_facets.end());
      ASSERT(rad_facets == dd_facets, "Zero-config RAD facet set mismatch on 4D hypercube.");
   }

   void testNonOrthogonalAffineShearedPolytope()
   {
      // Sheared 3D parallelepiped: image of [-1, 1]^3 under non-orthogonal unimodular shear
      // (x, y, z) -> (x + 2y + 3z + 5, y - z - 2, z + 1).
      // Euclidean distances/angles are completely distorted, yet affine Aut group is still B_3 of order 48!
      Matrix<int> sheared;
      for ( int sx = -1; sx <= 1; sx += 2 )
      {
         for ( int sy = -1; sy <= 1; sy += 2 )
         {
            for ( int sz = -1; sz <= 1; sz += 2 )
            {
               sheared.push_back(Row<int>{
                  sx + 2 * sy + 3 * sz + 5,
                  sy - sz - 2,
                  sz + 1,
                  1
               });
            }
         }
      }
      const PermutationGroup g = detectSymmetryGroup(sheared, tag::facet{});
      ASSERT(g.order() == 48ULL, "Projective Gram detector must recover full affine B_3 (order 48) on sheared cube.");

      Matrix<int> rad_facets = recursiveAdjacencyDecomposition(
         sheared, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 1, tag::facet{});
      Matrix<int> dd_facets = fourierMotzkinElimination(sheared);
      std::sort(rad_facets.begin(), rad_facets.end());
      std::sort(dd_facets.begin(), dd_facets.end());
      ASSERT(rad_facets == dd_facets, "Zero-config RAD facet mismatch on sheared 3D cube.");
   }

   void testLowerDimensionalSimplexAndPermutahedron()
   {
      // Permutahedron P_4 in R^4 (embedded on hyperplane x0+x1+x2+x3 = 10, 24 vertices):
      // Aut(P_4) = S_4 x Z_2 of order 48 (coordinate permutations + order reversal v_i -> 5 - v_i)!
      Row<int> base{1, 2, 3, 4};
      Matrix<int> perm4;
      do
      {
         perm4.push_back(Row<int>{base[0], base[1], base[2], base[3], 1});
      }
      while ( std::next_permutation(base.begin(), base.end()) );

      const PermutationGroup g = detectSymmetryGroup(perm4, tag::facet{});
      ASSERT(g.order() == 48ULL, "Expected |Aut(Permutahedron P_4)| == 48.");

      const Equations<int> eqs = extractEquations(perm4);
      ASSERT(eqs.size() == 1u, "Permutahedron P_4 must have 1 affine equation.");

      Matrix<int> rad_facets = recursiveAdjacencyDecomposition(
         perm4, Maps{}, Matrix<int>{}, eqs, InputOrder::Auto, 2, tag::facet{});
      ASSERT(rad_facets.size() == 14u, "Permutahedron P_4 must have 14 facets.");
   }

   void testMixedVerticesAndRays()
   {
      // Unbounded prism over a square: 4 base vertices (+/-1, +/-1, 0, 1) + 1 ray (0, 0, 1, 0).
      // Vertex-vs-ray separation must keep the ray fixed while detecting D_4 (order 8) on the square base.
      const Matrix<int> prism{
         { 1,  1, 0, 1},
         { 1, -1, 0, 1},
         {-1,  1, 0, 1},
         {-1, -1, 0, 1},
         { 0,  0, 1, 0}
      };
      const PermutationGroup g = detectSymmetryGroup(prism, tag::facet{});
      ASSERT(g.order() == 8ULL, "Expected D_4 (order 8) fixing the ray and permuting the 4 base vertices.");

      Matrix<int> rad_facets = recursiveAdjacencyDecomposition(
         prism, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 1, tag::facet{});
      Matrix<int> dd_facets = fourierMotzkinElimination(prism);
      std::sort(rad_facets.begin(), rad_facets.end());
      std::sort(dd_facets.begin(), dd_facets.end());
      ASSERT(rad_facets == dd_facets, "Zero-config RAD mismatch on unbounded square-base prism.");
   }

   void testHRepresentationSymmetries()
   {
      // H-representation of [0, 1]^3 with homogenization row (0, 0, 0, -1):
      // 6 facet inequalities (-x_i <= 0, x_i - 1 <= 0) must yield full B_3 symmetry of order 48!
      const Matrix<int> cube3_h{
         {-1,  0,  0,  0},
         { 1,  0,  0, -1},
         { 0, -1,  0,  0},
         { 0,  1,  0, -1},
         { 0,  0, -1,  0},
         { 0,  0,  1, -1},
         { 0,  0,  0, -1}
      };
      const PermutationGroup g = detectSymmetryGroup(cube3_h, tag::vertex{});
      ASSERT(g.order() == 48ULL, "H-rep of [0,1]^3 must detect full affine B_3 symmetry of order 48.");

      Matrix<int> rad_verts = recursiveAdjacencyDecomposition(
         cube3_h, Maps{}, Matrix<int>{}, Equations<int>{}, InputOrder::Auto, 2, tag::vertex{});
      ASSERT(rad_verts.size() == 8u, "Zero-config H->V RAD on [0,1]^3 must emit all 8 vertices.");
   }

   void testAsymmetricPolytope()
   {
      const Matrix<int> asym{
         {0, 0, 0, 1},
         {1, 0, 0, 1},
         {0, 2, 0, 1},
         {0, 0, 5, 1},
         {3, 7, 11, 1}
      };
      const PermutationGroup g = detectSymmetryGroup(asym, tag::facet{});
      ASSERT(g.isTrivial() && g.order() == 1ULL, "Asymmetric 3D polytope must have trivial symmetry group.");
   }

   void testSafeAndBigIntegerTypes()
   {
      Matrix<SafeInteger> tri_safe{
         {SafeInteger(1), SafeInteger(0), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(1), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(0), SafeInteger(1), SafeInteger(1)}
      };
      ASSERT(detectSymmetryGroup(tri_safe, tag::facet{}).order() == 6ULL, "SafeInteger S_3 symmetry failed.");

      Matrix<BigInteger> tri_big{
         {BigInteger(1), BigInteger(0), BigInteger(0), BigInteger(1)},
         {BigInteger(0), BigInteger(1), BigInteger(0), BigInteger(1)},
         {BigInteger(0), BigInteger(0), BigInteger(1), BigInteger(1)}
      };
      ASSERT(detectSymmetryGroup(tri_big, tag::facet{}).order() == 6ULL, "BigInteger S_3 symmetry failed.");
   }
}
