
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_input_order.h"
#include "big_integer.h"
#include "safe_integer.h"

#include <algorithm>
#include <array>
#include <numeric>
#include <random>

using namespace panda;

namespace
{
   void testValidPermutations();
   void testClusteredModeIgnoresNoisyColumn();
   void testSupportBlockSparseFirst();
   void testDetermineGoodInputOrder();
   void testBigIntegerSupport();

   bool isValidPermutation(const std::vector<std::size_t>& perm, const std::size_t n)
   {
      if ( perm.size() != n )
      {
         return false;
      }
      if ( n <= 1 )
      {
         return (n == 0 || perm[0] == 0);
      }
      auto copy = perm;
      std::sort(copy.begin(), copy.end());
      for ( std::size_t i = 0; i < n; ++i )
      {
         if ( copy[i] != i )
         {
            return false;
         }
      }
      return true;
   }
}

int main()
try
{
   testValidPermutations();
   testClusteredModeIgnoresNoisyColumn();
   testSupportBlockSparseFirst();
   testDetermineGoodInputOrder();
   testBigIntegerSupport();
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

namespace
{
   void testValidPermutations()
   {
      const std::array<InputOrder, 9> orders = {{
         InputOrder::NoSorting,
         InputOrder::LexicographicAscending,
         InputOrder::LexicographicDescending,
         InputOrder::NonZeroEntriesAscending,
         InputOrder::NonZeroEntriesDescending,
         InputOrder::Reverse,
         InputOrder::ClusteredMode,
         InputOrder::SupportBlock,
         InputOrder::Auto
      }};

      const Matrix<int> empty_mat;
      const Matrix<int> single_row{{1, -2, 0, 1}};
      const Matrix<int> sample{{1, 0, -1, 1}, {0, 0, 0, 1}, {-1, 2, 0, 1}, {0, 1, 1, 1}};

      for ( const auto order : orders )
      {
         ASSERT(isValidPermutation(algorithm::computeInputOrder(empty_mat, order), 0), "Empty permutation invalid.");
         ASSERT(isValidPermutation(algorithm::computeInputOrder(single_row, order), 1), "Single-row permutation invalid.");
         const auto perm = algorithm::computeInputOrder(sample, order);
         ASSERT(isValidPermutation(perm, sample.size()), "Sample permutation invalid.");
         const auto reordered = algorithm::applyInputOrder(sample, perm);
         ASSERT(reordered.size() == sample.size(), "Reordered matrix size mismatch.");
      }
   }

   void testClusteredModeIgnoresNoisyColumn()
   {
      // Column 0 has distinct values 0..7 (noisy), columns 1..3 are 3-cube 0/1 coordinates, column 4 is constant 1.
      Matrix<int> cube;
      for ( int mask = 0; mask < 8; ++mask )
      {
         const int noisy = (mask * 5 + 3) % 8;
         cube.push_back({noisy, (mask >> 0) & 1, (mask >> 1) & 1, (mask >> 2) & 1, 1});
      }
      const auto perm = algorithm::computeInputOrder(cube, InputOrder::ClusteredMode);
      const auto sorted = algorithm::applyInputOrder(cube, perm);
      // Verify the 4 rows with one 0/1 coordinate == 0 are grouped together in the first half.
      bool found_grouped_bit_col = false;
      for ( std::size_t col = 1; col <= 3; ++col )
      {
         bool first_half_zero = true;
         bool second_half_one = true;
         for ( std::size_t i = 0; i < 4; ++i )
         {
            first_half_zero = first_half_zero && (sorted[i][col] == 0);
         }
         for ( std::size_t i = 4; i < 8; ++i )
         {
            second_half_one = second_half_one && (sorted[i][col] == 1);
         }
         if ( first_half_zero && second_half_one )
         {
            found_grouped_bit_col = true;
         }
      }
      ASSERT(found_grouped_bit_col, "ClusteredMode should prioritize 0/1 structure over noisy high-cardinality column.");
   }

   void testSupportBlockSparseFirst()
   {
      // Dense coupling row placed first in input, followed by sparse 1-variable box inequalities.
      Matrix<int> ieqs{
         {1, 1, 1, -2},
         {0, 0, -1, 0},
         {0, -1, 0, 0},
         {-1, 0, 0, 0},
         {1, 0, 0, -1},
         {0, 1, 0, -1},
         {0, 0, 1, -1}
      };
      const auto perm = algorithm::computeInputOrder(ieqs, InputOrder::SupportBlock);
      const auto sorted = algorithm::applyInputOrder(ieqs, perm);
      // The dense row {1, 1, 1, -2} should NOT be first; sparse single-variable rows should come earlier.
      const auto first_nz = static_cast<std::size_t>(std::count_if(sorted.front().cbegin(), sorted.front().cend() - 1, [](const int v) { return v != 0; }));
      ASSERT(first_nz == 1, "SupportBlock should start with sparse rows before dense coupling rows.");
   }

   void testDetermineGoodInputOrder()
   {
      // 6-cube shuffled vertices (V->H)
      Matrix<SafeInteger> cube;
      for ( int mask = 0; mask < 64; ++mask )
      {
         Row<SafeInteger> r(7, SafeInteger(1));
         for ( std::size_t j = 0; j < 6; ++j )
         {
            r[j] = SafeInteger((mask >> j) & 1);
         }
         cube.push_back(std::move(r));
      }
      std::mt19937 rng(42);
      std::shuffle(cube.begin(), cube.end(), rng);

      const auto perm = algorithm::determineGoodInputOrder(cube);
      ASSERT(isValidPermutation(perm, cube.size()), "determineGoodInputOrder must return a valid permutation.");

      auto ordered = algorithm::applyInputOrder(cube, perm);
      auto facets_ordered = algorithm::fourierMotzkinElimination(ordered, InputOrder::NoSorting);
      auto facets_auto = algorithm::fourierMotzkinElimination(cube, InputOrder::Auto);
      std::sort(facets_ordered.begin(), facets_ordered.end());
      std::sort(facets_auto.begin(), facets_auto.end());
      ASSERT(facets_ordered.size() == 12, "6-cube must have 12 facets.");
      ASSERT(facets_ordered == facets_auto, "Ordered DD and Auto DD must produce identical facets.");
   }

   void testBigIntegerSupport()
   {
      Matrix<BigInteger> square{
         {BigInteger(1), BigInteger(1), BigInteger(1)},
         {BigInteger(0), BigInteger(1), BigInteger(1)},
         {BigInteger(1), BigInteger(0), BigInteger(1)},
         {BigInteger(0), BigInteger(0), BigInteger(1)}
      };
      const auto perm = algorithm::determineGoodInputOrder(square);
      ASSERT(isValidPermutation(perm, square.size()), "BigInteger determineGoodInputOrder invalid.");
      auto facets = algorithm::fourierMotzkinElimination(square, InputOrder::Auto);
      ASSERT(facets.size() == 4, "Square with BigInteger must have 4 facets.");
   }
}
