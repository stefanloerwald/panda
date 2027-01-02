
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include "algorithm_recursive_adjacency_decomposition.h"

#include <algorithm>
#include <cstddef>
#include <set>
#include <utility>
#include <vector>

#include "algorithm_classes.h"
#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_map_operations.h"
#include "algorithm_matrix_operations.h"
#include "algorithm_row_operations.h"
#include "big_integer.h"
#include "safe_integer.h"

using namespace panda;

namespace
{
   template <typename Integer>
   std::set<Row<Integer>> canonicalRowSet(const Matrix<Integer>& mat, const Equations<Integer>& eqs = Equations<Integer>{})
   {
      std::set<Row<Integer>> out;
      for ( const auto& r : mat )
      {
         Row<Integer> norm = eqs.empty() ? r : algorithm::normalize(r, eqs);
         const Integer g = algorithm::gcd(norm);
         if ( g > 1 )
         {
            norm /= g;
         }
         out.insert(std::move(norm));
      }
      return out;
   }

   template <typename Integer, typename TagType>
   std::set<Row<Integer>> expandOrbits(const Matrix<Integer>& reps,
                                       const Maps& maps,
                                       const Equations<Integer>& eqs,
                                       TagType tag)
   {
      const Maps eff_maps = eqs.empty() ? maps : algorithm::normalize(maps, eqs);
      std::set<Row<Integer>> expanded;
      for ( const auto& rep : reps )
      {
         Row<Integer> r = eqs.empty() ? rep : algorithm::normalize(rep, eqs);
         const Integer g = algorithm::gcd(r);
         if ( g > 1 )
         {
            r /= g;
         }
         if ( eff_maps.empty() )
         {
            expanded.insert(std::move(r));
         }
         else
         {
            const auto cls = algorithm::getClass(r, eff_maps, tag);
            for ( auto elem : cls )
            {
               if ( !eqs.empty() )
               {
                  elem = algorithm::normalize(std::move(elem), eqs);
               }
               const Integer eg = algorithm::gcd(elem);
               if ( eg > 1 )
               {
                  elem /= eg;
               }
               expanded.insert(std::move(elem));
            }
         }
      }
      return expanded;
   }

   template <typename Integer>
   Matrix<Integer> makeHypercubeVertices(const std::size_t d)
   {
      Matrix<Integer> V;
      const std::size_t n = std::size_t{1} << d;
      V.reserve(n);
      for ( std::size_t mask = 0; mask < n; ++mask )
      {
         Row<Integer> v(d + 1u, Integer(0));
         for ( std::size_t i = 0; i < d; ++i )
         {
            v[i] = ((mask >> i) & 1u) ? Integer(1) : Integer(0);
         }
         v[d] = Integer(1);
         V.push_back(std::move(v));
      }
      return V;
   }

   Maps makeHypercubeMaps(const std::size_t d)
   {
      Maps maps;
      // Flip coordinate 0: x0 -> 1 - x0 (in homogeneous coords: -x0 + x_d)
      {
         Map m(d + 1u);
         m[0].push_back(std::make_pair(0u, -1));
         m[0].push_back(std::make_pair(static_cast<unsigned int>(d), 1));
         for ( std::size_t i = 1; i <= d; ++i )
         {
            m[i].push_back(std::make_pair(static_cast<unsigned int>(i), 1));
         }
         maps.push_back(std::move(m));
      }
      // Adjacent coordinate swaps (i, i+1)
      for ( std::size_t i = 0; i + 1u < d; ++i )
      {
         Map m(d + 1u);
         for ( std::size_t j = 0; j <= d; ++j )
         {
            std::size_t target = j;
            if ( j == i )
            {
               target = i + 1u;
            }
            else if ( j == i + 1u )
            {
               target = i;
            }
            m[j].push_back(std::make_pair(static_cast<unsigned int>(target), 1));
         }
         maps.push_back(std::move(m));
      }
      return maps;
   }

   template <typename Integer>
   Matrix<Integer> makeCutPolytopeVertices(const std::size_t n)
   {
      const std::size_t d = n * (n - 1u) / 2u;
      std::vector<std::pair<std::size_t, std::size_t>> edges;
      edges.reserve(d);
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t j = i + 1u; j < n; ++j )
         {
            edges.push_back(std::make_pair(i, j));
         }
      }
      const std::size_t num_v = std::size_t{1} << (n - 1u);
      Matrix<Integer> V;
      V.reserve(num_v);
      for ( std::size_t mask = 0; mask < num_v; ++mask )
      {
         Row<Integer> v(d + 1u, Integer(0));
         for ( std::size_t e = 0; e < d; ++e )
         {
            const std::size_t a = edges[e].first;
            const std::size_t b = edges[e].second;
            const std::size_t sa = (a == 0u) ? 0u : ((mask >> (a - 1u)) & 1u);
            const std::size_t sb = (b == 0u) ? 0u : ((mask >> (b - 1u)) & 1u);
            v[e] = (sa != sb) ? Integer(1) : Integer(0);
         }
         v[d] = Integer(1);
         V.push_back(std::move(v));
      }
      return V;
   }

   Maps makeCutPolytopeMaps(const std::size_t n)
   {
      const std::size_t d = n * (n - 1u) / 2u;
      std::vector<std::vector<unsigned int>> eid(n, std::vector<unsigned int>(n, 0u));
      unsigned int idx = 0u;
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t j = i + 1u; j < n; ++j )
         {
            eid[i][j] = idx;
            eid[j][i] = idx;
            ++idx;
         }
      }

      Maps maps;
      // Node transposition (0, 1)
      {
         Map m(d + 1u);
         for ( std::size_t i = 0; i < n; ++i )
         {
            for ( std::size_t j = i + 1u; j < n; ++j )
            {
               const std::size_t pi = (i == 0u) ? 1u : ((i == 1u) ? 0u : i);
               const std::size_t pj = (j == 0u) ? 1u : ((j == 1u) ? 0u : j);
               m[eid[i][j]].push_back(std::make_pair(eid[pi][pj], 1));
            }
         }
         m[d].push_back(std::make_pair(static_cast<unsigned int>(d), 1));
         maps.push_back(std::move(m));
      }
      // Node n-cycle (0 -> 1 -> ... -> n-1 -> 0)
      {
         Map m(d + 1u);
         for ( std::size_t i = 0; i < n; ++i )
         {
            for ( std::size_t j = i + 1u; j < n; ++j )
            {
               const std::size_t pi = (i + 1u) % n;
               const std::size_t pj = (j + 1u) % n;
               m[eid[i][j]].push_back(std::make_pair(eid[pi][pj], 1));
            }
         }
         m[d].push_back(std::make_pair(static_cast<unsigned int>(d), 1));
         maps.push_back(std::move(m));
      }
      // Switching symmetry at node 0: flip all edges incident to node 0
      {
         Map m(d + 1u);
         for ( std::size_t i = 0; i < n; ++i )
         {
            for ( std::size_t j = i + 1u; j < n; ++j )
            {
               const unsigned int e = eid[i][j];
               if ( i == 0u || j == 0u )
               {
                  m[e].push_back(std::make_pair(e, -1));
                  m[e].push_back(std::make_pair(static_cast<unsigned int>(d), 1));
               }
               else
               {
                  m[e].push_back(std::make_pair(e, 1));
               }
            }
         }
         m[d].push_back(std::make_pair(static_cast<unsigned int>(d), 1));
         maps.push_back(std::move(m));
      }
      return maps;
   }

   void testSmallPolytopes();
   void testHypercubesFacetAndVertex();
   void testMultiFoldPyramid();
   void testLowerDimensionalWithEquations();
   void testUnboundedWithRays();
   void testSymmetricCutPolytopes();
   void testKnownSeedsAndBigInteger();
}

int main()
try
{
   testSmallPolytopes();
   testHypercubesFacetAndVertex();
   testMultiFoldPyramid();
   testLowerDimensionalWithEquations();
   testUnboundedWithRays();
   testSymmetricCutPolytopes();
   testKnownSeedsAndBigInteger();
   return 0;
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

namespace
{
   void testSmallPolytopes()
   {
      // 2D triangle
      Matrix<SafeInteger> tri = {
         {SafeInteger(0), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(1), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(1), SafeInteger(1)}
      };
      const auto tri_rad = algorithm::recursiveAdjacencyDecomposition(
         tri, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 1, tag::facet{});
      const auto tri_dd = algorithm::fourierMotzkinElimination(tri, InputOrder::Auto);
      ASSERT(tri_rad.size() == 3u, "Triangle must have 3 facets.");
      ASSERT(canonicalRowSet(tri_rad) == canonicalRowSet(tri_dd), "Triangle facets must match DD.");

      // 2D octagon
      Matrix<SafeInteger> oct = {
         {SafeInteger(2), SafeInteger(1), SafeInteger(1)},
         {SafeInteger(1), SafeInteger(2), SafeInteger(1)},
         {SafeInteger(-1), SafeInteger(2), SafeInteger(1)},
         {SafeInteger(-2), SafeInteger(1), SafeInteger(1)},
         {SafeInteger(-2), SafeInteger(-1), SafeInteger(1)},
         {SafeInteger(-1), SafeInteger(-2), SafeInteger(1)},
         {SafeInteger(1), SafeInteger(-2), SafeInteger(1)},
         {SafeInteger(2), SafeInteger(-1), SafeInteger(1)}
      };
      const auto oct_rad = algorithm::recursiveAdjacencyDecomposition(
         oct, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::facet{});
      const auto oct_dd = algorithm::fourierMotzkinElimination(oct, InputOrder::Auto);
      ASSERT(oct_rad.size() == 8u, "Octagon must have 8 facets.");
      ASSERT(canonicalRowSet(oct_rad) == canonicalRowSet(oct_dd), "Octagon facets must match DD.");
   }

   void testHypercubesFacetAndVertex()
   {
      // 4-cube V -> H without symmetry
      const auto cube4_v = makeHypercubeVertices<SafeInteger>(4u);
      const auto cube4_maps = makeHypercubeMaps(4u);
      const auto cube4_h_dd = algorithm::fourierMotzkinElimination(cube4_v, InputOrder::Auto);
      const auto cube4_h_nosym = algorithm::recursiveAdjacencyDecomposition(
         cube4_v, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::facet{});
      ASSERT(cube4_h_nosym.size() == 8u, "4-cube must have 8 facets.");
      ASSERT(canonicalRowSet(cube4_h_nosym) == canonicalRowSet(cube4_h_dd), "4-cube facets without symmetry must match DD.");

      // 4-cube V -> H with full B_4 symmetry (1 class of 8 facets)
      std::size_t cb_count = 0u;
      const auto cube4_h_sym = algorithm::recursiveAdjacencyDecomposition(
         cube4_v, cube4_maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::facet{},
         std::function<void(const Row<SafeInteger>&)>([&cb_count](const Row<SafeInteger>&) { ++cb_count; }));
      ASSERT(cube4_h_sym.size() == 1u, "4-cube with B_4 symmetry must have 1 facet class.");
      ASSERT(cb_count == 1u, "on_new_class callback must fire once per class.");
      ASSERT(expandOrbits(cube4_h_sym, cube4_maps, Equations<SafeInteger>{}, tag::facet{}) == canonicalRowSet(cube4_h_dd),
             "4-cube facet class expansion must match DD.");

      // 4-cube H -> V with full B_4 symmetry (1 class of 16 vertices)
      const auto cube4_v_sym = algorithm::recursiveAdjacencyDecomposition(
         cube4_h_dd, cube4_maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::vertex{});
      ASSERT(cube4_v_sym.size() == 1u, "4-cube with B_4 symmetry must have 1 vertex class.");
      ASSERT(expandOrbits(cube4_v_sym, cube4_maps, Equations<SafeInteger>{}, tag::vertex{}) == canonicalRowSet(cube4_v),
             "4-cube vertex class expansion must recover all 16 vertices.");

      // 5-cube V -> H with B_5 symmetry (1 class of 10 facets)
      const auto cube5_v = makeHypercubeVertices<SafeInteger>(5u);
      const auto cube5_maps = makeHypercubeMaps(5u);
      const auto cube5_h_sym = algorithm::recursiveAdjacencyDecomposition(
         cube5_v, cube5_maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 4, tag::facet{});
      ASSERT(cube5_h_sym.size() == 1u, "5-cube with B_5 symmetry must have 1 facet class.");
      ASSERT(expandOrbits(cube5_h_sym, cube5_maps, Equations<SafeInteger>{}, tag::facet{}).size() == 10u,
             "5-cube facet class expansion must produce 10 facets.");
   }

   void testMultiFoldPyramid()
   {
      // 3-fold pyramid over a 3-cube in R^6 (8 base vertices + 3 apices = 11 vertices, dim 6).
      // Must have 6 (base cube facets) + 3 (apex facets) = 9 facets.
      const auto base = makeHypercubeVertices<SafeInteger>(3u);
      Matrix<SafeInteger> V;
      V.reserve(base.size() + 3u);
      for ( const auto& b : base )
      {
         Row<SafeInteger> v(7u, SafeInteger(0));
         v[0] = b[0];
         v[1] = b[1];
         v[2] = b[2];
         v[6] = SafeInteger(1);
         V.push_back(std::move(v));
      }
      for ( std::size_t a = 0; a < 3u; ++a )
      {
         Row<SafeInteger> apex(7u, SafeInteger(0));
         apex[3u + a] = SafeInteger(1);
         apex[6] = SafeInteger(1);
         V.push_back(std::move(apex));
      }

      const auto rad = algorithm::recursiveAdjacencyDecomposition(
         V, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::facet{});
      const auto dd = algorithm::fourierMotzkinElimination(V, InputOrder::Auto);
      ASSERT(rad.size() == 9u, "3-fold pyramid over 3-cube must have 9 facets.");
      ASSERT(canonicalRowSet(rad) == canonicalRowSet(dd), "3-fold pyramid facets must match DD.");
   }

   void testLowerDimensionalWithEquations()
   {
      // 3-simplex embedded in R^4 on the hyperplane x0 + x1 + x2 + x3 = 1
      Matrix<SafeInteger> V = {
         {SafeInteger(1), SafeInteger(0), SafeInteger(0), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(1), SafeInteger(0), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(0), SafeInteger(1), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(0), SafeInteger(0), SafeInteger(1), SafeInteger(1)}
      };
      const auto eqs = algorithm::extractEquations(V);
      ASSERT(eqs.size() == 1u, "3-simplex in R^4 must have 1 equation.");

      // Cyclic shift symmetry on coordinates 0..3
      Maps maps;
      {
         Map m(5u);
         m[0].push_back(std::make_pair(1u, 1));
         m[1].push_back(std::make_pair(2u, 1));
         m[2].push_back(std::make_pair(3u, 1));
         m[3].push_back(std::make_pair(0u, 1));
         m[4].push_back(std::make_pair(4u, 1));
         maps.push_back(std::move(m));
      }

      const auto dd = algorithm::fourierMotzkinElimination(V, InputOrder::Auto);
      const auto rad = algorithm::recursiveAdjacencyDecomposition(
         V, maps, Matrix<SafeInteger>{}, eqs, InputOrder::Auto, 1, tag::facet{});
      ASSERT(rad.size() == 1u, "Symmetric 3-simplex in R^4 must have 1 facet class.");
      ASSERT(expandOrbits(rad, maps, eqs, tag::facet{}) == canonicalRowSet(dd, eqs),
             "Lower-dimensional facet class expansion must match normalized DD.");
   }

   void testUnboundedWithRays()
   {
      // Unbounded polyhedron in R^3: vertices (1,0,0), (0,1,0), (0,0,1) + rays (1,0,0), (0,1,0), (0,0,1)
      Matrix<SafeInteger> V = {
         {SafeInteger(1), SafeInteger(0), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(1), SafeInteger(0), SafeInteger(1)},
         {SafeInteger(0), SafeInteger(0), SafeInteger(1), SafeInteger(1)},
         {SafeInteger(1), SafeInteger(0), SafeInteger(0), SafeInteger(0)},
         {SafeInteger(0), SafeInteger(1), SafeInteger(0), SafeInteger(0)},
         {SafeInteger(0), SafeInteger(0), SafeInteger(1), SafeInteger(0)}
      };
      const auto dd_h = algorithm::fourierMotzkinElimination(V, InputOrder::Auto);
      const auto rad_h = algorithm::recursiveAdjacencyDecomposition(
         V, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 1, tag::facet{});
      ASSERT(dd_h.size() == 4u, "Truncated nonnegative orthant in R^3 must have 4 facets.");
      ASSERT(rad_h.size() == 4u, "Truncated nonnegative orthant in R^3 must have 4 facets.");
      ASSERT(canonicalRowSet(rad_h) == canonicalRowSet(dd_h), "Unbounded V->H facets must match DD.");

      // Reverse H -> V (append homogenization inequality 0 <= 1 as input::inequalities does)
      Matrix<SafeInteger> h_hom = dd_h;
      h_hom.push_back(Row<SafeInteger>{SafeInteger(0), SafeInteger(0), SafeInteger(0), SafeInteger(-1)});
      const auto rad_v = algorithm::recursiveAdjacencyDecomposition(
         h_hom, Maps{}, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 1, tag::vertex{});
      ASSERT(rad_v.size() == 6u, "Truncated nonnegative orthant H->V must recover 6 vertices/rays.");
      ASSERT(canonicalRowSet(rad_v) == canonicalRowSet(V), "Unbounded H->V vertices/rays must match input V.");
   }

   void testSymmetricCutPolytopes()
   {
      // CUT(5): 16 vertices in R^10, |G| = 1920, 2 facet classes, 56 facets total.
      {
         const auto V = makeCutPolytopeVertices<SafeInteger>(5u);
         const auto maps = makeCutPolytopeMaps(5u);
         const auto dd = algorithm::fourierMotzkinElimination(V, InputOrder::Auto);
         ASSERT(dd.size() == 56u, "CUT(5) must have 56 facets.");
         const auto rad = algorithm::recursiveAdjacencyDecomposition(
            V, maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 2, tag::facet{});
         ASSERT(rad.size() == 2u, "CUT(5) must have 2 facet symmetry classes.");
         ASSERT(expandOrbits(rad, maps, Equations<SafeInteger>{}, tag::facet{}) == canonicalRowSet(dd),
                "CUT(5) orbit expansion must match DD.");
      }

      // CUT(6): 32 vertices in R^15, |G| = 23040, 3 facet classes, 368 facets total.
      {
         const auto V = makeCutPolytopeVertices<SafeInteger>(6u);
         const auto maps = makeCutPolytopeMaps(6u);
         const auto rad1 = algorithm::recursiveAdjacencyDecomposition(
            V, maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 1, tag::facet{});
         const auto rad4 = algorithm::recursiveAdjacencyDecomposition(
            V, maps, Matrix<SafeInteger>{}, Equations<SafeInteger>{}, InputOrder::Auto, 4, tag::facet{});
         ASSERT(rad1.size() == 3u, "CUT(6) (1 thread) must have 3 facet symmetry classes.");
         ASSERT(rad4.size() == 3u, "CUT(6) (4 threads) must have 3 facet symmetry classes.");
         const auto expanded = expandOrbits(rad4, maps, Equations<SafeInteger>{}, tag::facet{});
         ASSERT(expanded.size() == 368u, "CUT(6) orbit expansion must yield all 368 facets.");
         const auto dd = algorithm::fourierMotzkinElimination(V, InputOrder::Auto);
         ASSERT(expanded == canonicalRowSet(dd), "CUT(6) orbit expansion must exactly match DD.");
      }
   }

   void testKnownSeedsAndBigInteger()
   {
      // CUT(5) with BigInteger and a known triangle facet seed
      const auto V = makeCutPolytopeVertices<BigInteger>(5u);
      const auto maps = makeCutPolytopeMaps(5u);
      // Triangle inequality: x_{0,1} + x_{0,2} + x_{1,2} <= 2 -> e(0,1)=0, e(0,2)=1, e(1,2)=4
      Matrix<BigInteger> seeds = {
         {BigInteger(1), BigInteger(1), BigInteger(0), BigInteger(0),
          BigInteger(1), BigInteger(0), BigInteger(0), BigInteger(0),
          BigInteger(0), BigInteger(0), BigInteger(-2)}
      };
      const auto rad = algorithm::recursiveAdjacencyDecomposition(
         V, maps, seeds, Equations<BigInteger>{}, InputOrder::Auto, 2, tag::facet{});
      ASSERT(rad.size() == 2u, "CUT(5) with BigInteger and seed must have 2 facet classes.");
      const auto expanded = expandOrbits(rad, maps, Equations<BigInteger>{}, tag::facet{});
      ASSERT(expanded.size() == 56u, "CUT(5) BigInteger orbit expansion must yield 56 facets.");
   }
}
