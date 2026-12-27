
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#define COMPILE_TEMPLATE_ALGORITHM_INPUT_ORDER
#include "algorithm_input_order.h"
#undef COMPILE_TEMPLATE_ALGORITHM_INPUT_ORDER

#include <algorithm>
#include <cassert>
#include <numeric>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>

using namespace panda;

namespace
{
   /// Mode-centered, co-occurrence-clustered column lexicographic order.
   /// Runs in O(n * d * log(n) + d^2) time without integer arithmetic overflow.
   template <typename Integer>
   std::vector<std::size_t> clusteredModeOrder(const Matrix<Integer>& matrix)
   {
      const auto n = matrix.size();
      std::vector<std::size_t> perm(n);
      std::iota(perm.begin(), perm.end(), std::size_t{0});
      if ( n <= 1 || matrix[0].empty() )
      {
         return perm;
      }
      const auto d = matrix[0].size();

      std::vector<std::size_t> card(d, 0);
      std::vector<std::size_t> mode_freq(d, 0);
      std::vector<Integer> mode_val(d, Integer(0));
      std::vector<Integer> col_vals(n);
      for ( std::size_t c = 0; c < d; ++c )
      {
         for ( std::size_t i = 0; i < n; ++i )
         {
            col_vals[i] = matrix[i][c];
         }
         std::sort(col_vals.begin(), col_vals.end());
         std::size_t distinct = 0;
         std::size_t best_cnt = 0;
         Integer best_val(0);
         for ( std::size_t i = 0; i < n; )
         {
            std::size_t j = i + 1;
            while ( j < n && col_vals[j] == col_vals[i] )
            {
               ++j;
            }
            ++distinct;
            const auto cnt = j - i;
            if ( cnt > best_cnt || (cnt == best_cnt && col_vals[i] == 0) )
            {
               best_cnt = cnt;
               best_val = col_vals[i];
            }
            i = j;
         }
         card[c] = distinct;
         mode_freq[c] = best_cnt;
         mode_val[c] = best_val;
      }

      // Build sparse non-mode incidence lists for O(n * d + d^2) greedy column clustering.
      std::vector<std::vector<std::size_t>> col_non_mode_rows(d);
      std::vector<std::vector<std::size_t>> row_non_mode_cols(n);
      std::vector<std::size_t> new_row_count(d, 0);
      std::vector<bool> col_used(d, false);
      std::vector<std::size_t> const_cols;
      for ( std::size_t c = 0; c < d; ++c )
      {
         if ( card[c] <= 1 )
         {
            col_used[c] = true;
            const_cols.push_back(c);
            continue;
         }
         col_non_mode_rows[c].reserve(n - mode_freq[c]);
         for ( std::size_t i = 0; i < n; ++i )
         {
            if ( matrix[i][c] != mode_val[c] )
            {
               col_non_mode_rows[c].push_back(i);
               row_non_mode_cols[i].push_back(c);
            }
         }
         new_row_count[c] = col_non_mode_rows[c].size();
      }

      std::vector<std::size_t> cols;
      cols.reserve(d);
      std::vector<bool> row_active(n, false);
      const auto non_const_count = d - const_cols.size();
      for ( std::size_t step = 0; step < non_const_count; ++step )
      {
         std::size_t best_c = d;
         for ( std::size_t c = 0; c < d; ++c )
         {
            if ( col_used[c] )
            {
               continue;
            }
            if ( best_c == d ||
                 new_row_count[c] < new_row_count[best_c] ||
                 (new_row_count[c] == new_row_count[best_c] && mode_freq[c] > mode_freq[best_c]) ||
                 (new_row_count[c] == new_row_count[best_c] && mode_freq[c] == mode_freq[best_c] && card[c] < card[best_c]) )
            {
               best_c = c;
            }
         }
         col_used[best_c] = true;
         cols.push_back(best_c);
         for ( const auto row_idx : col_non_mode_rows[best_c] )
         {
            if ( !row_active[row_idx] )
            {
               row_active[row_idx] = true;
               for ( const auto col_idx : row_non_mode_cols[row_idx] )
               {
                  --new_row_count[col_idx];
               }
            }
         }
      }
      cols.insert(cols.end(), const_cols.cbegin(), const_cols.cend());

      // Sort rows lexicographically in clustered column order with mode value first per column.
      std::sort(perm.begin(), perm.end(), [&](const std::size_t a, const std::size_t b)
      {
         for ( const auto c : cols )
         {
            const auto& va = matrix[a][c];
            const auto& vb = matrix[b][c];
            if ( va == vb )
            {
               continue;
            }
            const bool ma = (va == mode_val[c]);
            const bool mb = (vb == mode_val[c]);
            if ( ma != mb )
            {
               return ma;
            }
            return va < vb;
         }
         return a < b;
      });
      return perm;
   }

   /// Greedy minimum-new-column sparse block order.
   /// Runs in O((n + nnz) * log(n)) time via an incremental min-heap.
   template <typename Integer>
   std::vector<std::size_t> supportBlockOrder(const Matrix<Integer>& matrix)
   {
      const auto n = matrix.size();
      std::vector<std::size_t> perm;
      if ( n == 0 )
      {
         return perm;
      }
      if ( n == 1 || matrix[0].empty() )
      {
         perm.resize(n);
         std::iota(perm.begin(), perm.end(), std::size_t{0});
         return perm;
      }
      const auto d = matrix[0].size();
      const auto active_cols = (d > 1) ? (d - 1) : d;

      // Precompute lexicographic rank once for fast O(1) tie-breaking.
      std::vector<std::size_t> lex_order(n);
      std::iota(lex_order.begin(), lex_order.end(), std::size_t{0});
      std::sort(lex_order.begin(), lex_order.end(), [&](const std::size_t a, const std::size_t b)
      {
         return matrix[a] < matrix[b];
      });
      std::vector<std::size_t> lex_rank(n, 0);
      for ( std::size_t r = 0; r < n; ++r )
      {
         lex_rank[lex_order[r]] = r;
      }

      std::vector<std::size_t> nz(n, 0);
      std::vector<std::vector<std::size_t>> col_rows(active_cols);
      std::vector<std::vector<std::size_t>> row_cols(n);
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t c = 0; c < active_cols; ++c )
         {
            if ( matrix[i][c] != 0 )
            {
               ++nz[i];
               col_rows[c].push_back(i);
               row_cols[i].push_back(c);
            }
         }
      }

      std::vector<std::size_t> new_cols = nz;
      std::vector<bool> col_seen(active_cols, false);
      std::vector<bool> row_used(n, false);

      using Entry = std::tuple<std::size_t, std::size_t, std::size_t, std::size_t>;
      std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> heap;
      for ( std::size_t i = 0; i < n; ++i )
      {
         heap.push(std::make_tuple(new_cols[i], nz[i], lex_rank[i], i));
      }

      perm.reserve(n);
      while ( perm.size() < n )
      {
         assert( !heap.empty() );
         const auto top = heap.top();
         heap.pop();
         const auto cur_new = std::get<0>(top);
         const auto row_idx = std::get<3>(top);
         if ( row_used[row_idx] || cur_new != new_cols[row_idx] )
         {
            continue;
         }
         row_used[row_idx] = true;
         perm.push_back(row_idx);
         for ( const auto c : row_cols[row_idx] )
         {
            if ( !col_seen[c] )
            {
               col_seen[c] = true;
               for ( const auto other : col_rows[c] )
               {
                  if ( !row_used[other] )
                  {
                     --new_cols[other];
                     heap.push(std::make_tuple(new_cols[other], nz[other], lex_rank[other], other));
                  }
               }
            }
         }
      }
      return perm;
   }
}

template <typename Integer>
std::vector<std::size_t> panda::algorithm::computeInputOrder(const Matrix<Integer>& matrix, const InputOrder order)
{
   const auto n = matrix.size();
   std::vector<std::size_t> perm(n);
   std::iota(perm.begin(), perm.end(), std::size_t{0});
   if ( n <= 1 )
   {
      return perm;
   }
   switch ( order )
   {
      case InputOrder::NoSorting:
      {
         return perm;
      }
      case InputOrder::Reverse:
      {
         std::reverse(perm.begin(), perm.end());
         return perm;
      }
      case InputOrder::LexicographicAscending:
      {
         std::sort(perm.begin(), perm.end(), [&](const std::size_t a, const std::size_t b)
         {
            return matrix[a] < matrix[b];
         });
         return perm;
      }
      case InputOrder::LexicographicDescending:
      {
         std::sort(perm.begin(), perm.end(), [&](const std::size_t a, const std::size_t b)
         {
            return matrix[a] > matrix[b];
         });
         return perm;
      }
      case InputOrder::NonZeroEntriesAscending:
      {
         std::vector<std::size_t> zeros(n, 0);
         for ( std::size_t i = 0; i < n; ++i )
         {
            zeros[i] = static_cast<std::size_t>(std::count(matrix[i].cbegin(), matrix[i].cend(), Integer(0)));
         }
         std::sort(perm.begin(), perm.end(), [&](const std::size_t a, const std::size_t b)
         {
            if ( zeros[a] != zeros[b] )
            {
               return zeros[a] > zeros[b];
            }
            return matrix[a] < matrix[b];
         });
         return perm;
      }
      case InputOrder::NonZeroEntriesDescending:
      {
         std::vector<std::size_t> zeros(n, 0);
         for ( std::size_t i = 0; i < n; ++i )
         {
            zeros[i] = static_cast<std::size_t>(std::count(matrix[i].cbegin(), matrix[i].cend(), Integer(0)));
         }
         std::sort(perm.begin(), perm.end(), [&](const std::size_t a, const std::size_t b)
         {
            if ( zeros[a] != zeros[b] )
            {
               return zeros[a] < zeros[b];
            }
            return matrix[a] < matrix[b];
         });
         return perm;
      }
      case InputOrder::ClusteredMode:
      case InputOrder::Auto:
      {
         return clusteredModeOrder(matrix);
      }
      case InputOrder::SupportBlock:
      {
         return supportBlockOrder(matrix);
      }
   }
   return perm;
}

template <typename Integer>
Matrix<Integer> panda::algorithm::applyInputOrder(const Matrix<Integer>& matrix, const std::vector<std::size_t>& permutation)
{
   assert( matrix.size() == permutation.size() );
   Matrix<Integer> result;
   result.reserve(matrix.size());
   for ( const auto idx : permutation )
   {
      assert( idx < matrix.size() );
      result.push_back(matrix[idx]);
   }
   return result;
}

template <typename Integer>
void panda::algorithm::sortMatrix(Matrix<Integer>& matrix, const InputOrder order)
{
   if ( order == InputOrder::NoSorting || order == InputOrder::Auto || matrix.size() <= 1 )
   {
      return;
   }
   const auto perm = computeInputOrder(matrix, order);
   matrix = applyInputOrder(matrix, perm);
}
