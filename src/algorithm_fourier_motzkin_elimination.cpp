
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#define COMPILE_TEMPLATE_ALGORITHM_FOURIER_MOTZKIN_ELIMINATION
#include "algorithm_fourier_motzkin_elimination.h"
#undef COMPILE_TEMPLATE_ALGORITHM_FOURIER_MOTZKIN_ELIMINATION

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <forward_list>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

#include "algorithm_input_order.h"
#include "algorithm_matrix_operations.h"
#include "algorithm_row_operations.h"
#include "bitset_fixed_size.h"
#include "bitset_variable_size.h"
#include "delayed_action.h"
#include "range.h"

using namespace panda;

namespace
{
   using Index = std::size_t;
   using Indices = std::vector<Index>;
   using ColumnIndex = std::size_t;
   /// Chooses the correct Bitset type for fixed-order phase two.
   template <typename Integer>
   void phaseTwoDispatch(Matrix<Integer>&, const Vertices<Integer>&);
   /// Chooses the correct Bitset type for automatic order selection / execution.
   template <typename Integer>
   std::pair<Matrix<Integer>, std::vector<std::size_t>> autoRaceDispatch(const Matrix<Integer>&, bool);
   /// The actual FME, named phase Two in Christof.
   template <typename Bitset, typename Integer>
   void phaseTwo(Matrix<Integer>&, const Vertices<Integer>&);
   /// Abortable phase Two.
   template <typename Bitset, typename Integer>
   void phaseTwoHeuristic(Matrix<Integer>&, const Vertices<Integer>&);
   /// Identifies indices of positive, zero and negative entries.
   template <typename Integer>
   std::tuple<Indices, Indices, Indices> getIndicesNZP(const Row<Integer>&);
   /// Identifies indices of positive, zero and negative entries.
   template <typename Integer, typename Bitset>
   std::tuple<Indices, Indices, Indices> getIndicesNZP(const Row<Integer>&, const std::vector<Bitset>&, const std::size_t);
   /// Replaces the system of matrix and indices.
   template <typename Bitset, typename Integer>
   std::pair<Matrix<Integer>, std::vector<Bitset>> updateSystem(
      const Matrix<Integer>&,
      const std::vector<Bitset>&,
      const Index,
      const std::tuple<Indices, Indices, Indices>&,
      const Row<Integer>&,
      const std::forward_list<std::tuple<Index, Index, Bitset>>&);
   /// Checks minimality of the new system.
   template <typename Bitset>
   bool isMinimal(const Bitset&, const std::forward_list<std::tuple<Index, Index, Bitset>>&, const std::size_t);
   /// After extraction of equations, zero columns remain that can be removed to reduce memory usage.
   template <typename Integer>
   std::vector<ColumnIndex> eliminateZeroColumns(Matrix<Integer>&, Vertices<Integer>&);
   /// After phase 2, zero columns need to be reinserted.
   template <typename Integer>
   void reinsertZeroColumns(Matrix<Integer>&, const std::vector<ColumnIndex>&);
   /// Initialization of bitsets in phase 2.
   template <typename Bitset, typename Integer>
   std::vector<Bitset> initializeR(const Matrix<Integer>&, const Vertices<Integer>&);
   /// Elimination of one ray.
   template <typename Bitset, typename Integer>
   void projection(Matrix<Integer>&, std::vector<Bitset>&, const Vertex<Integer>&, const Index);
   /// Executes full FME using the input's existing order.
   template <typename Integer>
   Matrix<Integer> fourierMotzkinEliminationFixedOrder(Matrix<Integer>);
   /// Strips all-zero and positive-scalar-duplicate rows while preserving first-occurrence order.
   template <typename Integer>
   void deduplicatePositiveRays(Matrix<Integer>&);
}

template <typename Integer>
Matrix<Integer> panda::algorithm::fourierMotzkinElimination(Matrix<Integer> input)
{
   return fourierMotzkinElimination(std::move(input), InputOrder::Auto);
}

template <typename Integer>
Matrix<Integer> panda::algorithm::fourierMotzkinElimination(Matrix<Integer> input, const InputOrder order)
{
   assert( !input.empty() );
   deduplicatePositiveRays(input);
   if ( order == InputOrder::Auto && input.size() > 1 )
   {
      return autoRaceDispatch(input, true).first;
   }
   if ( order != InputOrder::NoSorting && order != InputOrder::Auto )
   {
      algorithm::sortMatrix(input, order);
   }
   return fourierMotzkinEliminationFixedOrder(std::move(input));
}

template <typename Integer>
std::vector<std::size_t> panda::algorithm::determineGoodInputOrder(const Matrix<Integer>& input)
{
   if ( input.size() <= 1 )
   {
      std::vector<std::size_t> identity(input.size());
      std::iota(identity.begin(), identity.end(), std::size_t{0});
      return identity;
   }
   return autoRaceDispatch(input, false).second;
}

template <typename Integer>
Matrix<Integer> panda::algorithm::fourierMotzkinEliminationHeuristic(Matrix<Integer> input)
{
   assert( !input.empty() );
   deduplicatePositiveRays(input);
   algorithm::sortMatrix(input, InputOrder::ClusteredMode);
   auto matrix = input;
   appendNegativeIdentityMatrix(matrix);
   Indices used_indices;
   Indices equation_indices;
   std::tie(equation_indices, used_indices) = gaussianElimination(matrix);
   matrix.erase(matrix.begin(), matrix.begin() + static_cast<typename Matrix<Integer>::difference_type>(input.size()));
   assert( !matrix.empty() );
   assert( matrix.size() == matrix.back().size() );
   matrix = transpose(matrix);
   std::sort(equation_indices.rbegin(), equation_indices.rend());
   const auto equations = extractEquations(matrix, equation_indices);
   const auto zero_columns = eliminateZeroColumns(matrix, input);
   assert( std::is_sorted(used_indices.cbegin(), used_indices.cend()) );
   Vertices<Integer> used;
   used.reserve(used_indices.size());
   for ( auto it = used_indices.crbegin(); it != used_indices.crend(); ++it )
   {
      used.push_back(input[*it]);
      input.erase(input.begin() + static_cast<typename Matrix<Integer>::difference_type>(*it));
   }
   input.insert(input.begin(), used.cbegin(), used.cend());
   phaseTwoHeuristic<BitsetVariableSize>(matrix, input);
   reinsertZeroColumns(matrix, zero_columns);
   return matrix;
}

namespace
{
   template <typename Integer>
   void deduplicatePositiveRays(Matrix<Integer>& input)
   {
      if ( input.size() <= 1u )
      {
         return;
      }
      using KeyPair = std::pair<Row<Integer>, std::size_t>;
      std::vector<KeyPair> keyed;
      keyed.reserve(input.size());
      std::vector<bool> keep(input.size(), true);
      std::size_t kept_count = 0;
      for ( std::size_t i = 0; i < input.size(); ++i )
      {
         Row<Integer> nr = input[i];
         const auto g = algorithm::gcd(nr);
         if ( g == 0 )
         {
            keep[i] = false;
            continue;
         }
         if ( g > 1 )
         {
            nr /= g;
         }
         keyed.push_back(std::make_pair(std::move(nr), i));
      }
      if ( keyed.empty() )
      {
         input.resize(1u);
         return;
      }
      std::sort(keyed.begin(), keyed.end(), [](const KeyPair& a, const KeyPair& b)
      {
         if ( a.first != b.first )
         {
            return a.first < b.first;
         }
         return a.second < b.second;
      });
      ++kept_count;
      for ( std::size_t i = 1; i < keyed.size(); ++i )
      {
         if ( keyed[i].first == keyed[i - 1].first )
         {
            keep[keyed[i].second] = false;
         }
         else
         {
            ++kept_count;
         }
      }
      if ( kept_count == input.size() )
      {
         return;
      }
      Matrix<Integer> unique_rows;
      unique_rows.reserve(kept_count);
      for ( std::size_t i = 0; i < input.size(); ++i )
      {
         if ( keep[i] )
         {
            unique_rows.push_back(std::move(input[i]));
         }
      }
      input = std::move(unique_rows);
   }

   template <typename Integer>
   Matrix<Integer> fourierMotzkinEliminationFixedOrder(Matrix<Integer> input)
   {
      assert( !input.empty() );
      auto matrix = input;
      algorithm::appendNegativeIdentityMatrix(matrix);
      Indices used_indices;
      Indices equation_indices;
      std::tie(equation_indices, used_indices) = algorithm::gaussianElimination(matrix);
      matrix.erase(matrix.begin(), matrix.begin() + static_cast<typename Matrix<Integer>::difference_type>(input.size()));
      assert( !matrix.empty() );
      assert( matrix.size() == matrix.back().size() );
      matrix = algorithm::transpose(matrix);
      std::sort(equation_indices.rbegin(), equation_indices.rend());
      const auto equations = algorithm::extractEquations(matrix, equation_indices);
      const auto zero_columns = eliminateZeroColumns(matrix, input);
      assert( std::is_sorted(used_indices.cbegin(), used_indices.cend()) );
      Vertices<Integer> used;
      used.reserve(used_indices.size());
      for ( auto it = used_indices.crbegin(); it != used_indices.crend(); ++it )
      {
         used.push_back(input[*it]);
         input.erase(input.begin() + static_cast<typename Matrix<Integer>::difference_type>(*it));
      }
      input.insert(input.begin(), used.cbegin(), used.cend());
      phaseTwoDispatch(matrix, input);
      reinsertZeroColumns(matrix, zero_columns);
      return matrix;
   }
   /// Phase 2 of Fourier Motzkin Elimination needs an efficient encoding of sets.
   ///  A bitset is used for this encoding. However, bitsets with a dynamic number of
   ///  bits are less efficient than bitsets with a fixed maximum size.
   ///  This is due to stack versus heap performance.
   ///  As the number of bits equals the number of vertices, we can decide the optimal type beforehand.

   ///  As the stack size is limited, using fixed size bitsets is not scalable.
   ///  Hence, only for a small number of vertices, a fixed size bitset is used.
   ///  For all other, a generalized, heap-based, bitset is used.

   /// This method automatically chooses the optimal bitset type and executes the phase 2.
   template <typename Integer>
   void phaseTwoDispatch(Matrix<Integer>& matrix, const Vertices<Integer>& vertices)
   {
      assert( !vertices.empty() );
      static_assert(std::is_same<BitsetFixedSize<1u>::DataType, BitsetVariableSize::DataType>::value, "The datatypes of BitsetFixedSize and BitsetVariableSize do not match. This is crucial for the optimal choice of type.");
      const auto bitset_size = 1 + (vertices.size() - 1) / std::numeric_limits<typename BitsetFixedSize<1u>::DataType>::digits;
      if ( bitset_size <= 1u )
      {
         phaseTwo<BitsetFixedSize<1u>>(matrix, vertices);
      }
      else if ( bitset_size <= 2u )
      {
         phaseTwo<BitsetFixedSize<2u>>(matrix, vertices);
      }
      else if ( bitset_size <= 3u )
      {
         phaseTwo<BitsetFixedSize<3u>>(matrix, vertices);
      }
      else if ( bitset_size <= 4u )
      {
         phaseTwo<BitsetFixedSize<4u>>(matrix, vertices);
      }
      else if ( bitset_size <= 6u )
      {
         phaseTwo<BitsetFixedSize<6u>>(matrix, vertices);
      }
      else if ( bitset_size <= 8u )
      {
         phaseTwo<BitsetFixedSize<8u>>(matrix, vertices);
      }
      else if ( bitset_size <= 10u )
      {
         phaseTwo<BitsetFixedSize<10u>>(matrix, vertices);
      }
      else if ( bitset_size <= 12u )
      {
         phaseTwo<BitsetFixedSize<12u>>(matrix, vertices);
      }
      else if ( bitset_size <= 16u )
      {
         phaseTwo<BitsetFixedSize<16u>>(matrix, vertices);
      }
      else if ( bitset_size <= 20u )
      {
         phaseTwo<BitsetFixedSize<20u>>(matrix, vertices);
      }
      else if ( bitset_size <= 30u )
      {
         phaseTwo<BitsetFixedSize<30u>>(matrix, vertices);
      }
      else if ( bitset_size <= 40u )
      {
         phaseTwo<BitsetFixedSize<40u>>(matrix, vertices);
      }
      else if ( bitset_size <= 50u )
      {
         phaseTwo<BitsetFixedSize<50u>>(matrix, vertices);
      }
      else if ( bitset_size <= 75u )
      {
         phaseTwo<BitsetFixedSize<75u>>(matrix, vertices);
      }
      else if ( bitset_size <= 100u )
      {
         phaseTwo<BitsetFixedSize<100u>>(matrix, vertices);
      }
      else if ( bitset_size <= 150u )
      {
         phaseTwo<BitsetFixedSize<150u>>(matrix, vertices);
      }
      else if ( bitset_size <= 200u )
      {
         phaseTwo<BitsetFixedSize<200u>>(matrix, vertices);
      }
      else
      {
         phaseTwo<BitsetVariableSize>(matrix, vertices);
      }
   }

   template <typename Integer>
   Facets<Integer> extractFacets(const Matrix<Integer>& matrix, const Vertices<Integer>& vertices, const std::size_t start)
   {
      const auto& vs = vertices;
      Facets<Integer> facets;
      for ( const auto& row : matrix )
      {
         if ( std::all_of(vs.cbegin() + static_cast<typename Vertices<Integer>::difference_type>(start), vs.cend(), [&row](const Row<Integer>& v) { return row * v <= 0; }) )
         {
            facets.push_back(row);
         }
      }
      return facets;
   }

   template <typename Bitset>
   bool countCheck(const Bitset& Rn, const Bitset& Rp, const std::size_t max_count, const std::size_t max)
   {
      return Bitset::unionCount(Rn, Rp, max) <= max_count;
   }

   template <typename Bitset>
   bool containmentCheck(const Bitset& Rn, const Bitset& Rp, const std::size_t max, const std::vector<Bitset>& R, const Indices& indices_zero)
   {
      return std::all_of(indices_zero.cbegin(), indices_zero.cend(), [&](const std::size_t index_z)
      {
         return !Bitset::unionContains(Rn, Rp, R[index_z], max);
      });
   }

   template <typename Bitset>
   void pnrIteration(std::forward_list<std::tuple<Index, Index, Bitset>>& pnrs,
                     const std::size_t index_n,
                     const std::size_t index_p,
                     const Bitset& u,
                     const std::size_t max)
   {
      using Iterator = typename std::forward_list<std::tuple<Index, Index, Bitset>>::iterator;
      std::vector<Iterator> removal;
      for ( auto it = pnrs.begin(), bit = pnrs.before_begin(); it != pnrs.end(); ++it, ++bit )
      {
         const auto& Rpnr = std::get<2>(*it);
         if ( u.contains(Rpnr, max) )
         {
            return;
         }
         if ( Rpnr.contains(u, max) )
         {
            removal.push_back(bit);
         }
      }
      for ( const auto& entry : makeReverseRange(removal) )
      {
         pnrs.erase_after(entry);
      }
      pnrs.push_front(std::make_tuple(index_n, index_p, u));
   }

   template <typename Bitset, typename Integer>
   void projection(Matrix<Integer>& matrix, std::vector<Bitset>& R, const Vertex<Integer>& vertex, const Index index)
   {
      assert( !matrix.empty() );
      const auto d = vertex.size();
      assert( matrix.back().size() == d );
      assert( index >= d );
      const auto max_count = index + 2 - d;
      auto s = matrix * vertex;
      const auto indices = getIndicesNZP(s, R, index);
      const auto& indices_negative = std::get<0>(indices);
      const auto& indices_zero = std::get<1>(indices);
      const auto& indices_positive = std::get<2>(indices);
      std::forward_list<std::tuple<Index, Index, Bitset>> pnrs;
      for ( const auto& index_n : indices_negative )
      {
         const auto& Rn = R[index_n];
         for ( const auto& index_p : indices_positive )
         {
            const auto& Rp = R[index_p];
            if ( countCheck(Rn, Rp, max_count, index) )
            {
               if ( containmentCheck(Rn, Rp, index, R, indices_zero) )
               {
                  const auto u = Rn.merge(Rp, index);
                  pnrIteration(pnrs, index_n, index_p, u, index);
               }
            }
         }
      }
      std::tie(matrix, R) = updateSystem(matrix, R, index, indices, s, pnrs);
   }

   template <typename Integer>
   void detectBadRow(Matrix<Integer>& matrix)
   {
      for ( std::size_t j = 0; j < matrix.size(); ++j )
      {
         const auto& row = matrix[j];
         bool possible = true;
         for ( std::size_t k = 0; k + 1 < row.size() && possible; ++k )
         {
            possible = (row[k] == 0);
         }
         if ( possible && row.back() == -1 )
         {
            matrix.erase(matrix.begin() + static_cast<typename Matrix<Integer>::difference_type>(j));
         }
      }
   }

   template <typename Bitset, typename Integer>
   void phaseTwo(Matrix<Integer>& matrix, const Vertices<Integer>& vertices)
   {
      assert( !matrix.empty() );
      const auto d = matrix.back().size();
      auto R = initializeR<Bitset>(matrix, vertices);
      assert( d <= vertices.size() );
      for ( std::size_t i = d; i < vertices.size(); ++i )
      {
         const auto& vertex = vertices[i];
         auto action = makeDelayedAction([&]()
         {
            std::cerr << "Fourier-Motzkin Elimination step " << i + 1 << " / " << vertices.size() << ": " << matrix.size() << '\n';
         }, std::chrono::seconds(2));
         projection(matrix, R, vertex, i);
      }
      detectBadRow(matrix);
   }

   template <typename Bitset, typename Integer>
   void phaseTwoHeuristic(Matrix<Integer>& matrix, const Vertices<Integer>& vertices)
   {
      const auto d = matrix.size();
      auto R = initializeR<Bitset>(matrix, vertices);
      assert( d <= vertices.size() );
      for ( std::size_t i = d; i < vertices.size(); ++i )
      {
         auto facets = extractFacets(matrix, vertices, i);
         detectBadRow(facets);
         if ( !facets.empty() )
         {
            matrix = facets;
            break;
         }
         projection(matrix, R, vertices[i], i);
      }
   }

   template <typename Integer>
   std::tuple<Indices, Indices, Indices> getIndicesNZP(const Row<Integer>& s)
   {
      std::tuple<Indices, Indices, Indices> indices;
      auto& indices_negative = std::get<0>(indices);
      auto& indices_zero = std::get<1>(indices);
      auto& indices_positive = std::get<2>(indices);
      for ( std::size_t j = 0; j < s.size(); ++j )
      {
         if ( s[j] < 0 )
         {
            indices_negative.push_back(j);
         }
         else if ( s[j] == 0 )
         {
            indices_zero.push_back(j);
         }
         else // ( s[j] > 0 )
         {
            indices_positive.push_back(j);
         }
      }
      return indices;
   }

   template <typename Integer, typename Bitset>
   std::tuple<Indices, Indices, Indices> getIndicesNZP(const Row<Integer>& s, const std::vector<Bitset>& R, const std::size_t max)
   {
      auto indices = getIndicesNZP(s);
      auto& indices_zero = std::get<1>(indices);
      std::sort(indices_zero.begin(), indices_zero.end(), [&R, &max] (const Index& a, const Index& b) { return R[a].count(max) < R[b].count(max); });
      return indices;
   }

   template <typename Bitset, typename Integer>
   std::pair<Matrix<Integer>, std::vector<Bitset>> updateSystem(
      const Matrix<Integer>& matrix,
      const std::vector<Bitset>& R,
      const Index i,
      const std::tuple<Indices, Indices, Indices>& indices,
      const Row<Integer>& s,
      const std::forward_list<std::tuple<Index, Index, Bitset>>& pnrs)
   {
      const auto& indices_negative = std::get<0>(indices);
      const auto& indices_zero = std::get<1>(indices);
      Matrix<Integer> new_matrix;
      std::vector<Bitset> new_R;
      new_matrix.reserve(indices_negative.size() + indices_zero.size());
      new_R.reserve(indices_negative.size() + indices_zero.size());
      for ( const auto index_z : indices_zero )
      {
         new_matrix.push_back(matrix[index_z]);
         new_R.push_back(R[index_z]);
      }
      for ( const auto index_n : indices_negative )
      {
         new_matrix.push_back(matrix[index_n]);
         new_R.push_back(R[index_n]);
         new_R.back().set(i);
      }
      for ( const auto& pnr : pnrs )
      {
         const auto& index_n = std::get<0>(pnr);
         const auto& index_p = std::get<1>(pnr);
         new_matrix.push_back(s[index_p] * matrix[index_n] - s[index_n] * matrix[index_p]);
         const auto gcd_value = algorithm::gcd(new_matrix.back());
         if ( gcd_value > 1 )
         {
            new_matrix.back() /= gcd_value;
         }
         new_R.push_back(std::get<2>(pnr));
      }
      return std::make_pair(new_matrix, new_R);
   }

   template <typename Bitset>
   bool isMinimal(const Bitset& bitset, const std::forward_list<std::tuple<Index, Index, Bitset>>& pnrs, const std::size_t max)
   {
      for ( const auto& pnr : pnrs )
      {
         const auto& Rpnr = std::get<2>(pnr);
         if ( bitset.contains(Rpnr, max) )
         {
            return false;
         }
      }
      return true;
   }

   template <typename Integer>
   std::vector<ColumnIndex> eliminateZeroColumns(Matrix<Integer>& matrix, Vertices<Integer>& vertices)
   {
      Indices zero_columns;
      for ( std::size_t col = matrix.back().size(); col > 0; )
      {
         --col;
         const auto all_zero = std::all_of(matrix.cbegin(), matrix.cend(), [&col](const Row<Integer>& row)
         {
            return (row[col] == 0);
         });
         if ( all_zero )
         {
            zero_columns.push_back(col);
            for ( auto& row : matrix )
            {
               row.erase(row.begin() + static_cast<typename Row<Integer>::difference_type>(col));
            }
            for ( auto& vertex : vertices )
            {
               vertex.erase(vertex.begin() + static_cast<typename Vertex<Integer>::difference_type>(col));
            }
         }
      }
      assert( std::is_sorted(zero_columns.crbegin(), zero_columns.crend()) );
      return zero_columns;
   }

   template <typename Integer>
   void reinsertZeroColumns(Matrix<Integer>& matrix, const std::vector<ColumnIndex>& zero_columns)
   {
      assert( std::is_sorted(zero_columns.crbegin(), zero_columns.crend()) );
      for ( const auto col : makeReverseRange(zero_columns) )
      {
         for ( auto& row : matrix )
         {
            row.insert(row.begin() + static_cast<const typename Row<Integer>::difference_type>(col), Integer(0));
         }
      }
   }

   template <typename Bitset, typename Integer>
   std::vector<Bitset> initializeR(const Matrix<Integer>& matrix, const Vertices<Integer>& vertices)
   {
      assert( !matrix.empty() );
      assert( matrix.size() == matrix.back().size() );
      assert( !vertices.empty() );
      assert( matrix.back().size() == vertices.back().size() );
      const auto d = matrix.size();
      assert( d <= vertices.size() );
      std::vector<Bitset> R(matrix.size(), Bitset(vertices.size()));
      for ( std::size_t i = 0; i < matrix.size(); ++i )
      {
         const auto& row = matrix[i];
         for ( std::size_t j = 0; j < d; ++j )
         {
            const auto& vertex = vertices[j];
            if ( row * vertex < 0 )
            {
               R[i].set(j);
            }
         }
      }
      return R;
   }

   /// Bitset-independent Phase 1 result (instantiated once per Integer type, not per Bitset).
   template <typename Integer>
   struct PhaseOneData
   {
      Matrix<Integer> matrix;
      Vertices<Integer> vertices;
      std::vector<ColumnIndex> zero_columns;

      PhaseOneData()
      :
         matrix(),
         vertices(),
         zero_columns()
      {}
   };

   template <typename Integer>
   PhaseOneData<Integer> runPhaseOne(Matrix<Integer> input)
   {
      assert( !input.empty() );
      PhaseOneData<Integer> data;
      data.matrix = input;
      algorithm::appendNegativeIdentityMatrix(data.matrix);
      Indices used_indices;
      Indices equation_indices;
      std::tie(equation_indices, used_indices) = algorithm::gaussianElimination(data.matrix);
      data.matrix.erase(data.matrix.begin(), data.matrix.begin() + static_cast<typename Matrix<Integer>::difference_type>(input.size()));
      assert( !data.matrix.empty() );
      assert( data.matrix.size() == data.matrix.back().size() );
      data.matrix = algorithm::transpose(data.matrix);
      std::sort(equation_indices.rbegin(), equation_indices.rend());
      const auto equations = algorithm::extractEquations(data.matrix, equation_indices);
      (void)equations;
      data.zero_columns = eliminateZeroColumns(data.matrix, input);
      assert( std::is_sorted(used_indices.cbegin(), used_indices.cend()) );
      Vertices<Integer> used;
      used.reserve(used_indices.size());
      for ( auto it = used_indices.crbegin(); it != used_indices.crend(); ++it )
      {
         used.push_back(input[*it]);
         input.erase(input.begin() + static_cast<typename Vertices<Integer>::difference_type>(*it));
      }
      input.insert(input.begin(), used.cbegin(), used.cend());
      data.vertices = std::move(input);
      return data;
   }

   /// Snapshot of a candidate's state at the Stage 1 probe checkpoint for fair comparison.
   struct ProbeSnapshot
   {
      std::size_t step;
      std::size_t rows;
      uint64_t pending_pairs;
      bool valid;

      ProbeSnapshot() noexcept
      :
         step(0),
         rows(0),
         pending_pairs(0),
         valid(false)
      {}

      ProbeSnapshot(const std::size_t s, const std::size_t r, const uint64_t p, const bool v) noexcept
      :
         step(s),
         rows(r),
         pending_pairs(p),
         valid(v)
      {}
   };

   double estimateWorkFromSnapshot(const std::size_t total_vertices, const std::size_t dim, const ProbeSnapshot& snap) noexcept
   {
      const auto remaining = static_cast<double>(total_vertices - snap.step);
      const auto steps_done = static_cast<double>(snap.step > dim ? (snap.step - dim) : 1u);
      const auto row_count = static_cast<double>(snap.rows);
      return (remaining / steps_done) * (row_count * row_count + static_cast<double>(snap.pending_pairs));
   }

   /// Builds deduplicated candidate permutations for multi-round budgeted racing.
   template <typename Integer>
   std::vector<std::vector<std::size_t>> buildCandidatePermutations(const Matrix<Integer>& input)
   {
      const std::array<InputOrder, 5> portfolio = {{
         InputOrder::ClusteredMode,
         InputOrder::SupportBlock,
         InputOrder::LexicographicAscending,
         InputOrder::NonZeroEntriesDescending,
         InputOrder::NoSorting
      }};
      std::vector<std::vector<std::size_t>> perms;
      perms.reserve(portfolio.size());
      for ( const auto order : portfolio )
      {
         auto perm = algorithm::computeInputOrder(input, order);
         if ( std::find(perms.cbegin(), perms.cend(), perm) == perms.cend() )
         {
            perms.push_back(std::move(perm));
         }
      }
      return perms;
   }

   /// Executes one bounded/unbounded step of Phase 2. Returns false if paused before exceeding budget.
   template <typename Bitset, typename Integer>
   bool projectionStepBounded(Matrix<Integer>& matrix,
                              std::vector<Bitset>& R,
                              const Vertex<Integer>& vertex,
                              const Index step,
                              const std::size_t dim,
                              uint64_t& ops,
                              uint64_t& pending_pairs,
                              ProbeSnapshot& snapshot,
                              const uint64_t target_ops,
                              const bool bounded,
                              const uint64_t snapshot_ops)
   {
      const auto max_count = step + 2 - dim;
      const auto s = matrix * vertex;
      const auto indices = getIndicesNZP(s, R, step);
      const auto& indices_negative = std::get<0>(indices);
      const auto& indices_zero = std::get<1>(indices);
      const auto& indices_positive = std::get<2>(indices);
      const auto pairs = static_cast<uint64_t>(indices_negative.size()) * static_cast<uint64_t>(indices_positive.size());

      if ( snapshot_ops > 0 && !snapshot.valid && ops + pairs >= snapshot_ops )
      {
         snapshot = ProbeSnapshot(step, matrix.size(), pairs, true);
      }
      if ( bounded && (ops + pairs > target_ops * 2) )
      {
         pending_pairs = pairs;
         return false;
      }

      std::forward_list<std::tuple<Index, Index, Bitset>> pnrs;
      uint64_t step_ops = 0;
      for ( const auto& index_n : indices_negative )
      {
         const auto& Rn = R[index_n];
         for ( const auto& index_p : indices_positive )
         {
            const auto& Rp = R[index_p];
            ++step_ops;
            if ( countCheck(Rn, Rp, max_count, step) )
            {
               bool ok = true;
               for ( const auto& index_z : indices_zero )
               {
                  ++step_ops;
                  if ( Bitset::unionContains(Rn, Rp, R[index_z], step) )
                  {
                     ok = false;
                     break;
                  }
               }
               if ( ok )
               {
                  const auto u = Rn.merge(Rp, step);
                  pnrIteration(pnrs, index_n, index_p, u, step);
               }
            }
         }
      }
      ops += std::max<uint64_t>(1, step_ops);
      std::tie(matrix, R) = updateSystem(matrix, R, step, indices, s, pnrs);
      return true;
   }

   /// Resumable state for one candidate ordering in multi-round budgeted racing.
   template <typename Bitset, typename Integer>
   struct EliminationState
   {
      Matrix<Integer> matrix;
      Vertices<Integer> vertices;
      std::vector<Bitset> R;
      std::vector<ColumnIndex> zero_columns;
      std::size_t dim;
      std::size_t step;
      uint64_t ops;
      uint64_t pending_pairs;
      ProbeSnapshot snapshot;
      bool done;

      EliminationState()
      :
         matrix(),
         vertices(),
         R(),
         zero_columns(),
         dim(0),
         step(0),
         ops(0),
         pending_pairs(0),
         snapshot(),
         done(false)
      {}

      void initialize(const Matrix<Integer>& original_input, const std::vector<std::size_t>& perm)
      {
         auto phase1 = runPhaseOne(algorithm::applyInputOrder(original_input, perm));
         matrix = std::move(phase1.matrix);
         vertices = std::move(phase1.vertices);
         zero_columns = std::move(phase1.zero_columns);
         dim = matrix.back().size();
         R = initializeR<Bitset>(matrix, vertices);
         step = dim;
         if ( step >= vertices.size() )
         {
            finalize();
         }
      }

      void release()
      {
         matrix.clear();
         matrix.shrink_to_fit();
         vertices.clear();
         vertices.shrink_to_fit();
         R.clear();
         R.shrink_to_fit();
         zero_columns.clear();
         zero_columns.shrink_to_fit();
      }

      void finalize()
      {
         if ( !done )
         {
            detectBadRow(matrix);
            reinsertZeroColumns(matrix, zero_columns);
            done = true;
         }
      }

      double currentEstimatedWork() const noexcept
      {
         return estimateWorkFromSnapshot(vertices.size(), dim, ProbeSnapshot(step, matrix.size(), pending_pairs, true));
      }

      bool runUntilOps(const uint64_t target_ops, const bool bounded, const uint64_t snapshot_ops = 0)
      {
         pending_pairs = 0;
         while ( step < vertices.size() )
         {
            if ( !bounded )
            {
               auto action = makeDelayedAction([&]()
               {
                  std::cerr << "Fourier-Motzkin Elimination step " << step + 1 << " / " << vertices.size() << ": " << matrix.size() << '\n';
               }, std::chrono::seconds(2));
               projection(matrix, R, vertices[step], step);
               ++step;
               continue;
            }
            if ( !projectionStepBounded(matrix, R, vertices[step], step, dim, ops, pending_pairs, snapshot, target_ops, true, snapshot_ops) )
            {
               return false;
            }
            ++step;
            if ( snapshot_ops > 0 && !snapshot.valid && ops >= snapshot_ops )
            {
               snapshot = ProbeSnapshot(step, matrix.size(), 0, true);
            }
            if ( ops >= target_ops )
            {
               return false;
            }
         }
         finalize();
         return true;
      }
   };

   /// Multi-round successive-halving budgeted racing across deduplicated orthogonal static orderings.
   /// When complete == true, races survivors through bounded geometric rounds up to max_race_budget,
   /// then continues the winning candidate directly from its checkpoint.
   /// When complete == false, stops after the initial race round and returns the winning permutation.
   template <typename Bitset, typename Integer>
   std::pair<Matrix<Integer>, std::vector<std::size_t>> autoRaceImpl(const Matrix<Integer>& input, const bool complete)
   {
      const uint64_t probe_budget = 100000;
      const uint64_t fast_budget = 400000;
      const uint64_t max_race_budget = 4000000;

      auto perms = buildCandidatePermutations(input);
      std::vector<EliminationState<Bitset, Integer>> states(perms.size());
      std::vector<std::size_t> active;
      bool primary_overflowed = false;

      // Fast path: run primary candidate (ClusteredMode) up to fast_budget, snapshotting at probe_budget.
      try
      {
         states[0].initialize(input, perms[0]);
         if ( states[0].done || states[0].runUntilOps(fast_budget, true, probe_budget) )
         {
            return std::make_pair(std::move(states[0].matrix), std::move(perms[0]));
         }
         // If primary already completed >= 85% of input rows within fast_budget, avoid probing overhead.
         if ( states[0].step * 20 >= states[0].vertices.size() * 17 )
         {
            if ( complete )
            {
               states[0].runUntilOps(0, false);
            }
            return std::make_pair(std::move(states[0].matrix), std::move(perms[0]));
         }
         active.push_back(0);
      }
      catch ( const std::overflow_error& )
      {
         primary_overflowed = true;
         states[0].release();
      }

      // Stage 1: Probe remaining unique candidates up to probe_budget.
      for ( std::size_t k = 1; k < perms.size(); ++k )
      {
         try
         {
            states[k].initialize(input, perms[k]);
            if ( states[k].done || states[k].runUntilOps(probe_budget, true) )
            {
               return std::make_pair(std::move(states[k].matrix), std::move(perms[k]));
            }
            active.push_back(k);
         }
         catch ( const std::overflow_error& )
         {
            // Discard overflowing candidate if other candidates can succeed.
            states[k].release();
         }
      }

      if ( active.empty() )
      {
         if ( primary_overflowed )
         {
            throw std::overflow_error("Integer overflow in all candidate input orderings.");
         }
         return std::make_pair(Matrix<Integer>{}, std::move(perms[0]));
      }

      // Apples-to-apples ranking at probe_budget (using Stage 1 snapshot for primary candidate).
      auto probeScore = [&](const std::size_t idx) -> double
      {
         if ( idx == 0 && states[0].snapshot.valid )
         {
            return estimateWorkFromSnapshot(states[0].vertices.size(), states[0].dim, states[0].snapshot);
         }
         return states[idx].currentEstimatedWork();
      };
      std::sort(active.begin(), active.end(), [&](const std::size_t a, const std::size_t b)
      {
         return probeScore(a) < probeScore(b);
      });

      // Keep top 3 candidates for Stage 2 (400k ops) so a late-blooming sparse ordering is not
      // prematurely crowded out by two dense-prefix orderings at 100k ops.
      if ( active.size() > 3 )
      {
         for ( std::size_t i = 3; i < active.size(); ++i )
         {
            states[active[i]].release();
         }
         active.resize(3);
      }

      // Stage 2 (fast_budget = 400k): Advance top 3 to fast_budget, then narrow to top 2.
      // Stage 3+ (complete == true only): Advance top 2 through 1.6M -> 4.0M ops (~15 ms cap)
      // to catch mid-stage blowups without doubling runtime on long, well-behaved runs.
      const std::array<uint64_t, 3> race_budgets = {{fast_budget, fast_budget * 4, max_race_budget}};
      const std::size_t num_rounds = complete ? race_budgets.size() : 1u;
      for ( std::size_t round = 0; round < num_rounds && active.size() > 1; ++round )
      {
         const uint64_t round_budget = race_budgets[round];
         if ( round > 0 )
         {
            std::sort(active.begin(), active.end(), [&](const std::size_t a, const std::size_t b)
            {
               return states[a].currentEstimatedWork() < states[b].currentEstimatedWork();
            });
            if ( active.size() > 2 )
            {
               for ( std::size_t i = 2; i < active.size(); ++i )
               {
                  states[active[i]].release();
               }
               active.resize(2);
            }
            // If leader is already far ahead at comparable budget, skip extra rounds.
            if ( active.size() == 2 && states[active[0]].currentEstimatedWork() * 4.0 < states[active[1]].currentEstimatedWork() )
            {
               states[active[1]].release();
               active.resize(1);
               break;
            }
         }

         std::vector<std::size_t> survivors;
         for ( const auto idx : active )
         {
            if ( states[idx].ops < round_budget )
            {
               try
               {
                  if ( states[idx].runUntilOps(round_budget, true) )
                  {
                     return std::make_pair(std::move(states[idx].matrix), std::move(perms[idx]));
                  }
                  survivors.push_back(idx);
               }
               catch ( const std::overflow_error& )
               {
                  states[idx].release();
               }
            }
            else
            {
               survivors.push_back(idx);
            }
         }

         if ( survivors.empty() )
         {
            throw std::overflow_error("Integer overflow in all finalist input orderings.");
         }
         active = std::move(survivors);
      }

      if ( active.size() > 1 )
      {
         std::sort(active.begin(), active.end(), [&](const std::size_t a, const std::size_t b)
         {
            return states[a].currentEstimatedWork() < states[b].currentEstimatedWork();
         });
         for ( std::size_t i = 1; i < active.size(); ++i )
         {
            states[active[i]].release();
         }
      }

      const auto winner = active.front();
      if ( complete )
      {
         states[winner].runUntilOps(0, false);
      }
      return std::make_pair(std::move(states[winner].matrix), std::move(perms[winner]));
   }

   template <typename Integer>
   std::pair<Matrix<Integer>, std::vector<std::size_t>> autoRaceDispatch(const Matrix<Integer>& input, const bool complete)
   {
      assert( !input.empty() );
      static_assert(std::is_same<BitsetFixedSize<1u>::DataType, BitsetVariableSize::DataType>::value, "The datatypes of BitsetFixedSize and BitsetVariableSize do not match.");
      const auto bitset_size = 1 + (input.size() - 1) / std::numeric_limits<typename BitsetFixedSize<1u>::DataType>::digits;
      if ( bitset_size <= 1u )
      {
         return autoRaceImpl<BitsetFixedSize<1u>>(input, complete);
      }
      else if ( bitset_size <= 2u )
      {
         return autoRaceImpl<BitsetFixedSize<2u>>(input, complete);
      }
      else if ( bitset_size <= 4u )
      {
         return autoRaceImpl<BitsetFixedSize<4u>>(input, complete);
      }
      else if ( bitset_size <= 8u )
      {
         return autoRaceImpl<BitsetFixedSize<8u>>(input, complete);
      }
      else if ( bitset_size <= 16u )
      {
         return autoRaceImpl<BitsetFixedSize<16u>>(input, complete);
      }
      else if ( bitset_size <= 30u )
      {
         return autoRaceImpl<BitsetFixedSize<30u>>(input, complete);
      }
      else
      {
         return autoRaceImpl<BitsetVariableSize>(input, complete);
      }
   }
}


