
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#define COMPILE_TEMPLATE_ALGORITHM_RECURSIVE_ADJACENCY_DECOMPOSITION
#include "algorithm_recursive_adjacency_decomposition.h"
#undef COMPILE_TEMPLATE_ALGORITHM_RECURSIVE_ADJACENCY_DECOMPOSITION

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <exception>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "algorithm_classes.h"
#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_integer_operations.h"
#include "algorithm_map_operations.h"
#include "algorithm_matrix_operations.h"
#include "algorithm_row_operations.h"
#include "algorithm_symmetry_group.h"
#include "big_integer.h"
#include "safe_integer.h"

using namespace panda;
using namespace panda::algorithm;

namespace
{
   template <typename Integer>
   bool toDoubleSafe(const Integer& x, double& out)
   {
      out = static_cast<double>(x);
      return std::isfinite(out);
   }

   bool toDoubleSafe(const SafeInteger& x, double& out)
   {
      if ( x >= SafeInteger(std::numeric_limits<int>::min()) &&
           x <= SafeInteger(std::numeric_limits<int>::max()) )
      {
         out = static_cast<double>(static_cast<int>(x));
         return true;
      }
      std::ostringstream oss;
      oss << x;
      try
      {
         out = std::stod(oss.str());
         return std::isfinite(out);
      }
      catch ( ... )
      {
         return false;
      }
   }

   bool toDoubleSafe(const BigInteger& x, double& out)
   {
      if ( x >= BigInteger(std::numeric_limits<int>::min()) &&
           x <= BigInteger(std::numeric_limits<int>::max()) )
      {
         out = static_cast<double>(static_cast<int>(x));
         return true;
      }
      std::ostringstream oss;
      oss << x;
      try
      {
         out = std::stod(oss.str());
         return std::isfinite(out);
      }
      catch ( ... )
      {
         return false;
      }
   }

   template <typename Integer>
   bool fromInt64Safe(const std::int64_t v, Integer& out)
   {
      if ( v < static_cast<std::int64_t>(std::numeric_limits<Integer>::min()) ||
           v > static_cast<std::int64_t>(std::numeric_limits<Integer>::max()) )
      {
         return false;
      }
      out = static_cast<Integer>(v);
      return true;
   }

   bool fromInt64Safe(const std::int64_t v, SafeInteger& out)
   {
      out = SafeInteger(v);
      return true;
   }

   bool fromInt64Safe(const std::int64_t v, BigInteger& out)
   {
      out = BigInteger(v);
      return true;
   }

   template <typename Integer>
   std::int64_t toModP(const Integer& x, const std::int64_t mod)
   {
      std::int64_t r = static_cast<std::int64_t>(x) % mod;
      if ( r < 0 )
      {
         r += mod;
      }
      return r;
   }

   std::int64_t toModP(const SafeInteger& x, const std::int64_t mod)
   {
      const SafeInteger m(mod);
      SafeInteger r = x % m;
      if ( r < 0 )
      {
         r += m;
      }
      return static_cast<std::int64_t>(static_cast<int>(r));
   }

   std::int64_t toModP(const BigInteger& x, const std::int64_t mod)
   {
      const BigInteger m(mod);
      BigInteger r = x % m;
      if ( r < 0 )
      {
         r += m;
      }
      return static_cast<std::int64_t>(static_cast<int>(r));
   }

   template <typename Integer>
   void normalizePrimitive(Row<Integer>& row)
   {
      const Integer g = algorithm::gcd(row);
      if ( g > 1 )
      {
         row /= g;
      }
   }

   template <typename Integer>
   Integer dotProjected(const Row<Integer>& f,
                        const Row<Integer>& v,
                        const std::vector<std::size_t>& cols)
   {
      assert( f.size() == cols.size() );
      Integer sum(0);
      for ( std::size_t c = 0; c < cols.size(); ++c )
      {
         const Integer& vc = v[cols[c]];
         if ( vc != 0 && f[c] != 0 )
         {
            sum += f[c] * vc;
         }
      }
      return sum;
   }

   template <typename Integer>
   FaceBitset makeFaceBitset(const Matrix<Integer>& input,
                             const std::vector<std::size_t>& v_idx,
                             const std::vector<std::size_t>& cols,
                             const Row<Integer>& f)
   {
      FaceBitset b(input.size());
      for ( std::size_t i = 0; i < v_idx.size(); ++i )
      {
         if ( dotProjected(f, input[v_idx[i]], cols) == 0 )
         {
            b.set(v_idx[i]);
         }
      }
      return b;
   }

   std::int64_t i64Gcd(std::int64_t a, std::int64_t b) noexcept
   {
      if ( a < 0 ) a = -a;
      if ( b < 0 ) b = -b;
      while ( b != 0 )
      {
         const std::int64_t t = a % b;
         a = b;
         b = t;
      }
      return a;
   }

   std::pair<std::int64_t, std::int64_t> bestRational(const double x, const std::int64_t max_den)
   {
      if ( !std::isfinite(x) )
      {
         return std::make_pair(0LL, 0LL);
      }
      const bool neg = (x < 0.0);
      const double ax = std::fabs(x);
      if ( ax < 1e-11 )
      {
         return std::make_pair(0LL, 1LL);
      }
      std::int64_t h0 = 0;
      std::int64_t k0 = 1;
      std::int64_t h1 = 1;
      std::int64_t k1 = 0;
      double r = ax;
      for ( int iter = 0; iter < 40; ++iter )
      {
         const double fl = std::floor(r);
         if ( fl > 1e15 )
         {
            break;
         }
         const std::int64_t a = static_cast<std::int64_t>(fl);
         const std::int64_t h2 = a * h1 + h0;
         const std::int64_t k2 = a * k1 + k0;
         if ( k2 > max_den || k2 <= 0 )
         {
            break;
         }
         h0 = h1;
         k0 = k1;
         h1 = h2;
         k1 = k2;
         if ( std::fabs(static_cast<double>(h1) / static_cast<double>(k1) - ax) <= 1e-9 * std::max(1.0, ax) )
         {
            break;
         }
         const double rem = r - fl;
         if ( rem < 1e-12 )
         {
            break;
         }
         r = 1.0 / rem;
      }
      return std::make_pair(neg ? -h1 : h1, k1);
   }

   template <typename Integer>
   bool rationalizeVector(const std::vector<double>& u, Row<Integer>& out)
   {
      const std::size_t len = u.size();
      double max_abs = 0.0;
      for ( std::size_t i = 0; i < len; ++i )
      {
         max_abs = std::max(max_abs, std::fabs(u[i]));
      }
      if ( max_abs < 1e-12 )
      {
         return false;
      }
      double scale = max_abs;
      for ( std::size_t i = 0; i < len; ++i )
      {
         const double av = std::fabs(u[i]);
         if ( av > 1e-9 * max_abs && av < scale )
         {
            scale = av;
         }
      }

      std::vector<std::int64_t> num(len, 0);
      std::vector<std::int64_t> den(len, 1);
      std::int64_t lcm_den = 1;
      for ( std::size_t i = 0; i < len; ++i )
      {
         const double w = u[i] / scale;
         if ( std::fabs(w) < 1e-8 )
         {
            num[i] = 0;
            den[i] = 1;
            continue;
         }
         const std::pair<std::int64_t, std::int64_t> pr = bestRational(w, 2000000LL);
         if ( pr.second <= 0 )
         {
            return false;
         }
         num[i] = pr.first;
         den[i] = pr.second;
         const std::int64_t g = i64Gcd(lcm_den, pr.second);
         const std::int64_t q = lcm_den / g;
         if ( q > 1000000000000LL / pr.second )
         {
            return false;
         }
         lcm_den = q * pr.second;
      }

      std::vector<std::int64_t> vals(len, 0);
      std::int64_t g_all = 0;
      for ( std::size_t i = 0; i < len; ++i )
      {
         const std::int64_t mult = lcm_den / den[i];
         if ( num[i] != 0 && std::llabs(num[i]) > 100000000000000LL / mult )
         {
            return false;
         }
         vals[i] = num[i] * mult;
         if ( vals[i] != 0 )
         {
            g_all = (g_all == 0) ? std::llabs(vals[i]) : i64Gcd(g_all, vals[i]);
         }
      }
      if ( g_all == 0 )
      {
         return false;
      }
      out.assign(len, Integer(0));
      for ( std::size_t i = 0; i < len; ++i )
      {
         if ( !fromInt64Safe(vals[i] / g_all, out[i]) )
         {
            return false;
         }
      }
      return true;
   }

   bool invertMatrixDouble(const std::size_t n,
                           const std::vector<double>& a,
                           std::vector<double>& inv)
   {
      std::vector<double> m(a);
      inv.assign(n * n, 0.0);
      for ( std::size_t i = 0; i < n; ++i )
      {
         inv[i * n + i] = 1.0;
      }
      for ( std::size_t col = 0; col < n; ++col )
      {
         std::size_t piv = col;
         double best = std::fabs(m[col * n + col]);
         for ( std::size_t r = col + 1u; r < n; ++r )
         {
            const double v = std::fabs(m[r * n + col]);
            if ( v > best )
            {
               best = v;
               piv = r;
            }
         }
         if ( best < 1e-11 )
         {
            return false;
         }
         if ( piv != col )
         {
            for ( std::size_t c = 0; c < n; ++c )
            {
               std::swap(m[col * n + c], m[piv * n + c]);
               std::swap(inv[col * n + c], inv[piv * n + c]);
            }
         }
         const double d_inv = 1.0 / m[col * n + col];
         for ( std::size_t c = col; c < n; ++c )
         {
            m[col * n + c] *= d_inv;
         }
         for ( std::size_t c = 0; c < n; ++c )
         {
            inv[col * n + c] *= d_inv;
         }
         for ( std::size_t r = 0; r < n; ++r )
         {
            if ( r == col )
            {
               continue;
            }
            const double factor = m[r * n + col];
            if ( std::fabs(factor) < 1e-15 )
            {
               continue;
            }
            for ( std::size_t c = col; c < n; ++c )
            {
               m[r * n + c] -= factor * m[col * n + c];
            }
            for ( std::size_t c = 0; c < n; ++c )
            {
               inv[r * n + c] -= factor * inv[col * n + c];
            }
         }
      }
      return true;
   }

   std::int64_t modPow(std::int64_t a, std::int64_t e, const std::int64_t mod) noexcept
   {
      std::int64_t res = 1;
      a %= mod;
      while ( e > 0 )
      {
         if ( (e & 1LL) != 0 )
         {
            res = (res * a) % mod;
         }
         a = (a * a) % mod;
         e >>= 1;
      }
      return res;
   }

   /// Select maximal linearly independent subset of columns from `parent_cols` for rows `v_idx`,
   /// together with the corresponding basis row positions (indices into `v_idx`).
   template <typename Integer>
   std::size_t findLinearBasis(const Matrix<Integer>& input,
                               const std::vector<std::size_t>& v_idx,
                               const std::vector<std::size_t>& parent_cols,
                               std::vector<std::size_t>& out_cols,
                               std::vector<std::size_t>& out_basis_pos)
   {
      const std::size_t pdim = parent_cols.size();
      const std::int64_t mod = 1000000007LL;
      std::vector<std::size_t> piv_pos;
      std::vector<std::vector<std::int64_t>> basis;
      basis.reserve(pdim);
      out_basis_pos.clear();
      out_basis_pos.reserve(pdim);

      for ( std::size_t k = 0; k < v_idx.size() && basis.size() < pdim; ++k )
      {
         const Row<Integer>& vk = input[v_idx[k]];
         std::vector<std::int64_t> row(pdim);
         for ( std::size_t c = 0; c < pdim; ++c )
         {
            row[c] = toModP(vk[parent_cols[c]], mod);
         }
         for ( std::size_t b = 0; b < basis.size(); ++b )
         {
            const std::size_t pc = piv_pos[b];
            const std::int64_t factor = row[pc];
            if ( factor != 0 )
            {
               for ( std::size_t c = pc; c < pdim; ++c )
               {
                  row[c] -= (factor * basis[b][c]) % mod;
                  if ( row[c] < 0 )
                  {
                     row[c] += mod;
                  }
               }
            }
         }
         std::size_t new_pc = pdim;
         for ( std::size_t c = 0; c < pdim; ++c )
         {
            if ( row[c] != 0 )
            {
               new_pc = c;
               break;
            }
         }
         if ( new_pc < pdim )
         {
            const std::int64_t inv = modPow(row[new_pc], mod - 2, mod);
            for ( std::size_t c = new_pc; c < pdim; ++c )
            {
               row[c] = (row[c] * inv) % mod;
            }
            piv_pos.push_back(new_pc);
            basis.push_back(std::move(row));
            out_basis_pos.push_back(k);
         }
      }
      std::sort(piv_pos.begin(), piv_pos.end());
      out_cols.clear();
      out_cols.reserve(piv_pos.size());
      for ( std::size_t i = 0; i < piv_pos.size(); ++i )
      {
         out_cols.push_back(parent_cols[piv_pos[i]]);
      }
      return out_cols.size();
   }

   template <typename Integer>
   Matrix<Integer> extractProjectedMatrix(const Matrix<Integer>& input,
                                          const std::vector<std::size_t>& v_idx,
                                          const std::vector<std::size_t>& cols)
   {
      Matrix<Integer> mat;
      mat.reserve(v_idx.size());
      for ( std::size_t i = 0; i < v_idx.size(); ++i )
      {
         Row<Integer> r(cols.size(), Integer(0));
         const Row<Integer>& src = input[v_idx[i]];
         for ( std::size_t c = 0; c < cols.size(); ++c )
         {
            r[c] = src[cols[c]];
         }
         mat.push_back(std::move(r));
      }
      return mat;
   }

   /// Reconstruct the unique valid inequality (up to positive scaling) for a facet bitset E
   /// of the cone spanned by `v_idx` in projected coordinates `cols`.
   template <typename Integer>
   Row<Integer> ineqFromFacetBitset(const Matrix<Integer>& input,
                                    const std::vector<std::size_t>& v_idx,
                                    const std::vector<std::size_t>& cols,
                                    const FaceBitset& e_bits)
   {
      const std::size_t r = cols.size();
      std::vector<std::size_t> e_verts;
      e_verts.reserve(v_idx.size());
      std::size_t out_vi = v_idx.front();
      bool have_out = false;
      for ( std::size_t i = 0; i < v_idx.size(); ++i )
      {
         if ( e_bits.test(v_idx[i]) )
         {
            e_verts.push_back(v_idx[i]);
         }
         else if ( !have_out )
         {
            out_vi = v_idx[i];
            have_out = true;
         }
      }
      assert( have_out );

      std::vector<std::size_t> dummy_cols;
      std::vector<std::size_t> bpos;
      if ( findLinearBasis(input, e_verts, cols, dummy_cols, bpos) == r - 1u )
      {
         std::vector<double> bmat(r * r, 0.0);
         bool dbl_ok = true;
         for ( std::size_t i = 0; i < r - 1u && dbl_ok; ++i )
         {
            const Row<Integer>& v = input[e_verts[bpos[i]]];
            for ( std::size_t c = 0; c < r; ++c )
            {
               if ( !toDoubleSafe(v[cols[c]], bmat[i * r + c]) )
               {
                  dbl_ok = false;
                  break;
               }
            }
         }
         if ( dbl_ok )
         {
            const Row<Integer>& vo = input[out_vi];
            for ( std::size_t c = 0; c < r; ++c )
            {
               if ( !toDoubleSafe(vo[cols[c]], bmat[(r - 1u) * r + c]) )
               {
                  dbl_ok = false;
                  break;
               }
            }
         }
         std::vector<double> binv;
         if ( dbl_ok && invertMatrixDouble(r, bmat, binv) )
         {
            std::vector<double> col_u(r, 0.0);
            for ( std::size_t c = 0; c < r; ++c )
            {
               col_u[c] = -binv[c * r + (r - 1u)];
            }
            Row<Integer> f;
            if ( rationalizeVector(col_u, f) )
            {
               bool ok = true;
               for ( std::size_t i = 0; i < v_idx.size(); ++i )
               {
                  const Integer val = dotProjected(f, input[v_idx[i]], cols);
                  if ( e_bits.test(v_idx[i]) )
                  {
                     if ( val != 0 )
                     {
                        ok = false;
                        break;
                     }
                  }
                  else
                  {
                     if ( val >= 0 )
                     {
                        ok = false;
                        break;
                     }
                  }
               }
               if ( ok )
               {
                  normalizePrimitive(f);
                  return f;
               }
            }
         }
      }

      // Exact Integer fallback via PANDA's extractEquations on the tight generators of E.
      const Matrix<Integer> e_mat = extractProjectedMatrix(input, e_verts, cols);
      const Equations<Integer> eqs = algorithm::extractEquations(e_mat);
      assert( eqs.size() == 1u );
      Row<Integer> f = eqs.front();
      if ( dotProjected(f, input[out_vi], cols) > 0 )
      {
         f *= Integer(-1);
      }
      normalizePrimitive(f);
      return f;
   }

   /// Exact facet rotation around a child ridge R_sub in `child_cols` to obtain the adjacent facet
   /// of `parent_facet` in `parent_cols`. Uses double-precision optimal pivot selection followed by
   /// exact Integer updates + exact verification (zero cross-multiplication overflow).
   template <typename Integer>
   Row<Integer> rotateFacet(const Matrix<Integer>& input,
                            const std::vector<std::size_t>& v_idx,
                            const std::vector<std::size_t>& parent_cols,
                            const Row<Integer>& parent_facet,
                            const std::vector<Integer>& f_vals,
                            const std::vector<std::size_t>& child_cols,
                            const Row<Integer>& r_sub)
   {
      const std::size_t r = parent_cols.size();
      Row<Integer> rm(r, Integer(0));
      std::size_t ci = 0;
      for ( std::size_t pi = 0; pi < r; ++pi )
      {
         if ( ci < child_cols.size() && parent_cols[pi] == child_cols[ci] )
         {
            rm[pi] = r_sub[ci];
            ++ci;
         }
      }

      // Orient rm <= 0 on tight generators of parent_facet
      for ( std::size_t i = 0; i < v_idx.size(); ++i )
      {
         if ( f_vals[i] == 0 )
         {
            const Integer rv = dotProjected(rm, input[v_idx[i]], parent_cols);
            if ( rv != 0 )
            {
               if ( rv > 0 )
               {
                  rm *= Integer(-1);
               }
               break;
            }
         }
      }

      // First step: pick the best pivot via double ratio max_{f_vals[i] < 0} (rm*v_i) / (-f_vals[i]).
      std::size_t best_i = v_idx.size();
      double best_ratio = -std::numeric_limits<double>::infinity();
      bool all_dbl_ok = true;
      for ( std::size_t i = 0; i < v_idx.size(); ++i )
      {
         if ( f_vals[i] < 0 )
         {
            const Integer rv = dotProjected(rm, input[v_idx[i]], parent_cols);
            double d_rv = 0.0;
            double d_fv = 0.0;
            if ( toDoubleSafe(rv, d_rv) && toDoubleSafe(-f_vals[i], d_fv) && d_fv > 0.0 )
            {
               const double ratio = d_rv / d_fv;
               if ( best_i == v_idx.size() || ratio > best_ratio )
               {
                  best_ratio = ratio;
                  best_i = i;
               }
            }
            else
            {
               all_dbl_ok = false;
               if ( best_i == v_idx.size() )
               {
                  best_i = i;
               }
            }
         }
      }
      assert( best_i < v_idx.size() );
      (void)all_dbl_ok;

      // Apply exact Integer rotation step, then verify/refine until all generators satisfy rm * v <= 0.
      std::size_t pivot_i = best_i;
      while ( true )
      {
         Integer df = -f_vals[pivot_i];
         Integer dr = dotProjected(rm, input[v_idx[pivot_i]], parent_cols);
         const Integer g_ds = algorithm::gcd(df, dr);
         if ( g_ds > 1 )
         {
            df /= g_ds;
            dr /= g_ds;
         }
         rm *= df;
         rm += dr * parent_facet;
         normalizePrimitive(rm);

         // Exact validity check on all generators; if any violates rm * v > 0, pick worst violator.
         std::size_t viol_i = v_idx.size();
         Integer worst_val(0);
         for ( std::size_t i = 0; i < v_idx.size(); ++i )
         {
            if ( f_vals[i] < 0 )
            {
               const Integer val = dotProjected(rm, input[v_idx[i]], parent_cols);
               if ( val > worst_val )
               {
                  worst_val = val;
                  viol_i = i;
               }
            }
         }
         if ( viol_i == v_idx.size() )
         {
            break;
         }
         pivot_i = viol_i;
      }
      return rm;
   }

   /// Closed-form exact base-case solver for Simplex (m == r), Circuit (m == r + 1),
   /// and 2D Gale Diagram (m == r + 2), with exact Integer verification and automatic
   /// fallback to PANDA's `fourierMotzkinElimination(sub_mat, dd_order)`.
   template <typename Integer>
   Matrix<Integer> solveBaseCaseFacets(const Matrix<Integer>& input,
                                       const std::vector<std::size_t>& v_idx,
                                       const std::vector<std::size_t>& cols,
                                       const InputOrder dd_order)
   {
      const std::size_t m = v_idx.size();
      const std::size_t r = cols.size();

      // FAST PATH 1: SIMPLICIAL CONE (m == r)
      if ( m == r && r >= 2u )
      {
         std::vector<double> bmat(r * r, 0.0);
         bool dbl_ok = true;
         for ( std::size_t i = 0; i < r && dbl_ok; ++i )
         {
            const Row<Integer>& v = input[v_idx[i]];
            for ( std::size_t c = 0; c < r; ++c )
            {
               if ( !toDoubleSafe(v[cols[c]], bmat[i * r + c]) )
               {
                  dbl_ok = false;
                  break;
               }
            }
         }
         std::vector<double> binv;
         if ( dbl_ok && invertMatrixDouble(r, bmat, binv) )
         {
            Matrix<Integer> out;
            out.reserve(r);
            bool all_ok = true;
            std::vector<double> col_u(r, 0.0);
            for ( std::size_t j = 0; j < r; ++j )
            {
               for ( std::size_t c = 0; c < r; ++c )
               {
                  col_u[c] = -binv[c * r + j];
               }
               Row<Integer> f;
               if ( !rationalizeVector(col_u, f) )
               {
                  all_ok = false;
                  break;
               }
               bool ok = true;
               for ( std::size_t i = 0; i < r; ++i )
               {
                  const Integer val = dotProjected(f, input[v_idx[i]], cols);
                  if ( i == j )
                  {
                     if ( val >= 0 )
                     {
                        ok = false;
                        break;
                     }
                  }
                  else if ( val != 0 )
                  {
                     ok = false;
                     break;
                  }
               }
               if ( !ok )
               {
                  all_ok = false;
                  break;
               }
               normalizePrimitive(f);
               out.push_back(std::move(f));
            }
            if ( all_ok )
            {
               return out;
            }
         }
      }

      // FAST PATH 2: CIRCUIT CONE (m == r + 1)
      if ( m == r + 1u && r >= 2u )
      {
         std::vector<std::size_t> dummy_cols;
         std::vector<std::size_t> bpos;
         if ( findLinearBasis(input, v_idx, cols, dummy_cols, bpos) == r )
         {
            std::vector<bool> in_b(m, false);
            std::vector<std::size_t> ord_v;
            ord_v.reserve(m);
            for ( std::size_t i = 0; i < r; ++i )
            {
               in_b[bpos[i]] = true;
               ord_v.push_back(v_idx[bpos[i]]);
            }
            std::size_t extra_vi = 0;
            for ( std::size_t i = 0; i < m; ++i )
            {
               if ( !in_b[i] )
               {
                  extra_vi = v_idx[i];
                  break;
               }
            }

            std::vector<double> bmat(r * r, 0.0);
            bool dbl_ok = true;
            for ( std::size_t i = 0; i < r && dbl_ok; ++i )
            {
               const Row<Integer>& v = input[ord_v[i]];
               for ( std::size_t c = 0; c < r; ++c )
               {
                  if ( !toDoubleSafe(v[cols[c]], bmat[i * r + c]) )
                  {
                     dbl_ok = false;
                     break;
                  }
               }
            }
            std::vector<double> binv;
            if ( dbl_ok && invertMatrixDouble(r, bmat, binv) )
            {
               bool all_ok = true;
               std::vector<Row<Integer>> col_int(r);
               std::vector<Integer> t_val(r, Integer(0));
               std::vector<double> col_u(r, 0.0);
               for ( std::size_t j = 0; j < r; ++j )
               {
                  for ( std::size_t c = 0; c < r; ++c )
                  {
                     col_u[c] = binv[c * r + j];
                  }
                  if ( !rationalizeVector(col_u, col_int[j]) )
                  {
                     all_ok = false;
                     break;
                  }
                  const Integer sj = dotProjected(col_int[j], input[ord_v[j]], cols);
                  if ( sj == 0 )
                  {
                     all_ok = false;
                     break;
                  }
                  if ( sj < 0 )
                  {
                     col_int[j] *= Integer(-1);
                  }
                  for ( std::size_t i = 0; i < r; ++i )
                  {
                     if ( i != j && dotProjected(col_int[j], input[ord_v[i]], cols) != 0 )
                     {
                        all_ok = false;
                        break;
                     }
                  }
                  if ( !all_ok )
                  {
                     break;
                  }
                  t_val[j] = dotProjected(col_int[j], input[extra_vi], cols);
               }
               if ( all_ok )
               {
                  std::vector<std::size_t> i_pos;
                  std::vector<std::size_t> i_neg;
                  std::vector<std::size_t> i_zero;
                  for ( std::size_t j = 0; j < r; ++j )
                  {
                     if ( t_val[j] > 0 ) i_pos.push_back(j);
                     else if ( t_val[j] < 0 ) i_neg.push_back(j);
                     else i_zero.push_back(j);
                  }
                  // Pointed cone check: extra must not be a pure non-positive combination of basis.
                  if ( !i_pos.empty() )
                  {
                     try
                     {
                        Matrix<Integer> out;
                        out.reserve(i_zero.size() + i_pos.size() * (1u + i_neg.size()));
                        for ( std::size_t ki = 0; ki < i_zero.size(); ++ki )
                        {
                           Row<Integer> f = Integer(-1) * col_int[i_zero[ki]];
                           normalizePrimitive(f);
                           out.push_back(std::move(f));
                        }
                        for ( std::size_t pi = 0; pi < i_pos.size(); ++pi )
                        {
                           Row<Integer> f = Integer(-1) * col_int[i_pos[pi]];
                           normalizePrimitive(f);
                           out.push_back(std::move(f));
                        }
                        for ( std::size_t pi = 0; pi < i_pos.size(); ++pi )
                        {
                           const std::size_t p = i_pos[pi];
                           for ( std::size_t qi = 0; qi < i_neg.size(); ++qi )
                           {
                              const std::size_t q = i_neg[qi];
                              Integer tp = t_val[p];
                              Integer tq = t_val[q];
                              const Integer gt = algorithm::gcd(tp, tq);
                              if ( gt > 1 )
                              {
                                 tp /= gt;
                                 tq /= gt;
                              }
                              Row<Integer> f = tq * col_int[p] - tp * col_int[q];
                              normalizePrimitive(f);
                              out.push_back(std::move(f));
                           }
                        }
                        return out;
                     }
                     catch ( const std::overflow_error& )
                     {
                        // Fall through to DD
                     }
                  }
               }
            }
         }
      }

      // FAST PATH 3: 2D GALE DIAGRAM (m == r + 2)
      if ( m == r + 2u && r >= 3u )
      {
         std::vector<std::size_t> dummy_cols;
         std::vector<std::size_t> bpos;
         if ( findLinearBasis(input, v_idx, cols, dummy_cols, bpos) == r )
         {
            std::vector<bool> in_b(m, false);
            std::vector<std::size_t> ord_v;
            ord_v.reserve(m);
            for ( std::size_t i = 0; i < r; ++i )
            {
               in_b[bpos[i]] = true;
               ord_v.push_back(v_idx[bpos[i]]);
            }
            std::size_t extra1 = m;
            std::size_t extra2 = m;
            for ( std::size_t i = 0; i < m; ++i )
            {
               if ( !in_b[i] )
               {
                  if ( extra1 == m ) extra1 = v_idx[i];
                  else extra2 = v_idx[i];
               }
            }
            std::vector<double> bmat(r * r, 0.0);
            bool dbl_ok = true;
            for ( std::size_t i = 0; i < r && dbl_ok; ++i )
            {
               const Row<Integer>& v = input[ord_v[i]];
               for ( std::size_t c = 0; c < r; ++c )
               {
                  if ( !toDoubleSafe(v[cols[c]], bmat[i * r + c]) )
                  {
                     dbl_ok = false;
                     break;
                  }
               }
            }
            std::vector<double> binv;
            if ( dbl_ok && invertMatrixDouble(r, bmat, binv) )
            {
               bool all_ok = true;
               std::vector<Row<Integer>> col_int(r);
               std::vector<Integer> gx(m, Integer(0));
               std::vector<Integer> gy(m, Integer(0));
               std::vector<double> col_u(r, 0.0);
               for ( std::size_t j = 0; j < r; ++j )
               {
                  for ( std::size_t c = 0; c < r; ++c )
                  {
                     col_u[c] = binv[c * r + j];
                  }
                  if ( !rationalizeVector(col_u, col_int[j]) )
                  {
                     all_ok = false;
                     break;
                  }
                  const Integer sj = dotProjected(col_int[j], input[ord_v[j]], cols);
                  if ( sj == 0 )
                  {
                     all_ok = false;
                     break;
                  }
                  if ( sj < 0 )
                  {
                     col_int[j] *= Integer(-1);
                  }
                  for ( std::size_t i = 0; i < r; ++i )
                  {
                     if ( i != j && dotProjected(col_int[j], input[ord_v[i]], cols) != 0 )
                     {
                        all_ok = false;
                        break;
                     }
                  }
                  if ( !all_ok )
                  {
                     break;
                  }
                  gx[j] = dotProjected(col_int[j], input[extra1], cols);
                  gy[j] = dotProjected(col_int[j], input[extra2], cols);
               }
               gx[r] = Integer(-1);
               gy[r] = Integer(0);
               gx[r + 1u] = Integer(0);
               gy[r + 1u] = Integer(-1);

               if ( all_ok )
               {
                  try
                  {
                     // Verify pointedness: no non-zero positive combination can vanish on all m generators,
                     // i.e., ensure cone has no trivial redundant/opposite issue by checking all emitted facets
                     // and confirming at least r facets with valid signs are produced (and no generator is redundant).
                     bool has_redundant = false;
                     // A generator is redundant in a 2D Gale diagram iff its Gale vector lies in the open
                     // convex cone of two other vectors? No: positive circuits of size <= 3 ALWAYS give
                     // all extreme rays of the dual cone { w >= 0 : sum w_i g_i = 0 } even when generators
                     // are redundant, EXCEPT if the cone is not pointed (lineality space != 0), which occurs
                     // iff all g_i lie in a closed half-plane through 0 (leaving some w = 0 identically).
                     Matrix<Integer> out;
                     auto absVal = [](const Integer& x) -> Integer
                     {
                        return (x < 0) ? Integer(-x) : x;
                     };
                     auto pushComb = [&](const std::size_t i1, Integer m1,
                                         const std::size_t i2, Integer m2,
                                         const std::size_t i3, Integer m3)
                     {
                        Integer gm(0);
                        if ( i1 < m && m1 != 0 ) gm = (gm == 0) ? absVal(m1) : algorithm::gcd(gm, m1);
                        if ( i2 < m && m2 != 0 ) gm = (gm == 0) ? absVal(m2) : algorithm::gcd(gm, m2);
                        if ( i3 < m && m3 != 0 ) gm = (gm == 0) ? absVal(m3) : algorithm::gcd(gm, m3);
                        if ( gm > 1 )
                        {
                           m1 /= gm;
                           m2 /= gm;
                           m3 /= gm;
                        }
                        Row<Integer> f(r, Integer(0));
                        for ( std::size_t c = 0; c < r; ++c )
                        {
                           Integer val(0);
                           if ( i1 < r ) val -= m1 * col_int[i1][c];
                           if ( i2 < r ) val -= m2 * col_int[i2][c];
                           if ( i3 < r ) val -= m3 * col_int[i3][c];
                           f[c] = val;
                        }
                        bool nonzero = false;
                        for ( std::size_t c = 0; c < r; ++c )
                        {
                           if ( f[c] != 0 )
                           {
                              nonzero = true;
                              break;
                           }
                        }
                        if ( !nonzero )
                        {
                           has_redundant = true;
                           return;
                        }
                        normalizePrimitive(f);
                        out.push_back(std::move(f));
                     };

                     std::vector<std::size_t> nz;
                     nz.reserve(m);
                     for ( std::size_t i = 0; i < m; ++i )
                     {
                        if ( gx[i] == 0 && gy[i] == 0 )
                        {
                           pushComb(i, Integer(1), m, Integer(0), m, Integer(0));
                        }
                        else
                        {
                           nz.push_back(i);
                        }
                     }
                     const std::size_t nsz = nz.size();
                     for ( std::size_t ia = 0; ia < nsz; ++ia )
                     {
                        const std::size_t a = nz[ia];
                        for ( std::size_t ib = ia + 1u; ib < nsz; ++ib )
                        {
                           const std::size_t b = nz[ib];
                           if ( gx[a] * gy[b] - gy[a] * gx[b] == 0 &&
                                gx[a] * gx[b] + gy[a] * gy[b] < 0 )
                           {
                              const Integer ma = (gx[a] != 0) ? absVal(gx[b]) : absVal(gy[b]);
                              const Integer mb = (gx[a] != 0) ? absVal(gx[a]) : absVal(gy[a]);
                              pushComb(a, ma, b, mb, m, Integer(0));
                           }
                        }
                     }
                     for ( std::size_t ia = 0; ia < nsz; ++ia )
                     {
                        const std::size_t a = nz[ia];
                        for ( std::size_t ib = ia + 1u; ib < nsz; ++ib )
                        {
                           const std::size_t b = nz[ib];
                           const Integer c3 = gx[a] * gy[b] - gy[a] * gx[b];
                           if ( c3 == 0 )
                           {
                              continue;
                           }
                           const bool pos = (c3 > 0);
                           for ( std::size_t ic = ib + 1u; ic < nsz; ++ic )
                           {
                              const std::size_t c = nz[ic];
                              const Integer c1 = gx[b] * gy[c] - gy[b] * gx[c];
                              if ( pos ? (c1 <= 0) : (c1 >= 0) )
                              {
                                 continue;
                              }
                              const Integer c2 = gx[c] * gy[a] - gy[c] * gx[a];
                              if ( pos ? (c2 <= 0) : (c2 >= 0) )
                              {
                                 continue;
                              }
                              pushComb(a, absVal(c1), b, absVal(c2), c, absVal(c3));
                           }
                        }
                     }

                     // Only accept 2D Gale output when pointed (no zero rows) and non-empty
                     if ( !has_redundant && out.size() >= r )
                     {
                        // Deduplicate in case two non-extreme generators had identical Gale rays
                        std::sort(out.begin(), out.end());
                        out.erase(std::unique(out.begin(), out.end()), out.end());
                        return out;
                     }
                  }
                  catch ( const std::overflow_error& )
                  {
                     // Fall through to DD
                  }
               }
            }
         }
      }

      // GENERAL BASE CASE: PANDA Double Description with configured InputOrder.
      Matrix<Integer> sub_mat = extractProjectedMatrix(input, v_idx, cols);
      Matrix<Integer> res = algorithm::fourierMotzkinElimination(std::move(sub_mat), dd_order);

      // fourierMotzkinElimination unconditionally strips (0, ..., 0, -1) (intended to remove the
      // trivial homogenization facet 0 <= 1 at top level). On an arbitrary projected subcone,
      // however, the last projected column can correspond to a genuine ridge normal (0,...,0,-1),
      // so restore it if it defines a true facet of the projected cone.
      bool last_nonneg = true;
      bool last_has_pos = false;
      std::vector<std::size_t> last_zeros;
      last_zeros.reserve(m);
      const std::size_t last_col = cols[r - 1u];
      for ( std::size_t i = 0; i < m; ++i )
      {
         const Integer& val = input[v_idx[i]][last_col];
         if ( val < 0 )
         {
            last_nonneg = false;
            break;
         }
         if ( val == 0 )
         {
            last_zeros.push_back(v_idx[i]);
         }
         else
         {
            last_has_pos = true;
         }
      }
      if ( last_nonneg && last_has_pos && last_zeros.size() >= r - 1u )
      {
         std::vector<std::size_t> zc;
         std::vector<std::size_t> zb;
         if ( findLinearBasis(input, last_zeros, cols, zc, zb) == r - 1u )
         {
            Row<Integer> e_last(r, Integer(0));
            e_last[r - 1u] = Integer(-1);
            bool present = false;
            for ( std::size_t i = 0; i < res.size(); ++i )
            {
               if ( res[i] == e_last )
               {
                  present = true;
                  break;
               }
            }
            if ( !present )
            {
               res.push_back(std::move(e_last));
            }
         }
      }
      return res;
   }

   template <typename Integer>
   bool isTrivialHomogenizationRow(const Row<Integer>& row) noexcept
   {
      if ( row.empty() || row.back() >= 0 )
      {
         return false;
      }
      for ( std::size_t i = 0; i + 1u < row.size(); ++i )
      {
         if ( row[i] != 0 )
         {
            return false;
         }
      }
      return true;
   }

   /// Find at least one valid initial facet of the projected cone (v_idx, cols).
   template <typename Integer>
   Matrix<Integer> findInitialFacets(const Matrix<Integer>& input,
                                     const std::vector<std::size_t>& v_idx,
                                     const std::vector<std::size_t>& cols)
   {
      const std::size_t r = cols.size();
      Matrix<Integer> sub_mat = extractProjectedMatrix(input, v_idx, cols);
      Matrix<Integer> heur = algorithm::fourierMotzkinEliminationHeuristic(std::move(sub_mat));
      Matrix<Integer> valid;
      for ( std::size_t hi = 0; hi < heur.size(); ++hi )
      {
         Row<Integer> f = std::move(heur[hi]);
         if ( f.size() != r )
         {
            continue;
         }
         normalizePrimitive(f);
         bool ok = true;
         std::size_t zeros = 0;
         for ( std::size_t i = 0; i < v_idx.size(); ++i )
         {
            const Integer val = dotProjected(f, input[v_idx[i]], cols);
            if ( val > 0 )
            {
               ok = false;
               break;
            }
            if ( val == 0 )
            {
               ++zeros;
            }
         }
         if ( ok && zeros >= r - 1u && zeros < v_idx.size() )
         {
            valid.push_back(std::move(f));
         }
      }
      return valid;
   }

   inline std::size_t effectiveDDSlack(const std::size_t r, const PermutationGroup& h_group) noexcept
   {
      std::size_t base_slack = 8u;
      if ( r >= 29u )
      {
         base_slack = 24u;
      }
      else if ( r >= 21u )
      {
         base_slack = 16u;
      }
      else if ( r >= 15u )
      {
         base_slack = 12u;
      }

      if ( h_group.orderOverflowed() || h_group.order() >= 96ULL )
      {
         return base_slack;
      }
      if ( h_group.order() >= 16ULL )
      {
         return base_slack + 3u;
      }
      return base_slack + 6u;
   }

   template <typename Integer>
   struct OrbitFacet
   {
      Row<Integer> ineq;
      FaceBitset bitset;

      OrbitFacet() : ineq(), bitset() {}
      OrbitFacet(Row<Integer> f, FaceBitset b) : ineq(std::move(f)), bitset(std::move(b)) {}
   };

   struct GlobalFaceCache
   {
      std::mutex mtx;
      std::condition_variable cv;
      std::unordered_map<FaceBitset, std::vector<FaceBitset>, FaceBitsetHash> table;
      std::unordered_set<FaceBitset, FaceBitsetHash> in_flight;

      GlobalFaceCache() : mtx(), cv(), table(), in_flight() {}
   };

   inline std::vector<std::size_t> makeIndexRange(const std::size_t n)
   {
      std::vector<std::size_t> v(n);
      for ( std::size_t i = 0; i < n; ++i )
      {
         v[i] = i;
      }
      return v;
   }

   template <typename Integer>
   struct RecADContext
   {
      const Matrix<Integer>& input;
      const PermutationGroup& full_group;
      const OrbitalColoring& coloring;
      const InputOrder dd_order;
      const bool sampling;
      const std::size_t sampling_cutoff;
      const bool retain_results;
      const std::vector<std::size_t> all_cols;
      GlobalFaceCache cache;

      RecADContext(const Matrix<Integer>& in,
                   const PermutationGroup& grp,
                   const OrbitalColoring& col,
                   const InputOrder ord,
                   const bool samp,
                   const std::size_t samp_cut,
                   const bool retain)
      :
         input(in),
         full_group(grp),
         coloring(col),
         dd_order(ord),
         sampling(samp),
         sampling_cutoff(samp_cut),
         retain_results(retain),
         all_cols(makeIndexRange(in.empty() ? 0u : in.front().size())),
         cache()
      {}
   };

   template <typename Integer>
   std::vector<OrbitFacet<Integer>> recADCore(
      RecADContext<Integer>& ctx,
      const std::vector<std::size_t>& v_idx,
      const std::vector<std::size_t>& cols,
      const PermutationGroup& h_group,
      int depth,
      int num_threads,
      const Matrix<Integer>* initial_seeds,
      const std::function<void(const Row<Integer>&)>& on_root_orbit);

   template <typename Integer>
   std::vector<OrbitFacet<Integer>> recAD(
      RecADContext<Integer>& ctx,
      const std::vector<std::size_t>& v_idx,
      const std::vector<std::size_t>& cols,
      const PermutationGroup& h_group,
      const int depth,
      const int num_threads,
      const Matrix<Integer>* initial_seeds,
      const std::function<void(const Row<Integer>&)>& on_root_orbit)
   {
      const std::size_t m = v_idx.size();
      const std::size_t r = cols.size();

      // Depth >= 2 and non-trivial full group and non-trivial subface: check full-G canonical cache
      // with deadlock-free in-flight deduplication and full-G stabilizer upgrade.
      const std::size_t fast_dd_limit = std::min<std::size_t>(15u, effectiveDDSlack(r, h_group));
      if ( !ctx.sampling && depth >= 2 && !ctx.full_group.isTrivial() && m > r + fast_dd_limit )
      {
         FaceBitset b(ctx.input.size());
         for ( std::size_t i = 0; i < m; ++i )
         {
            b.set(v_idx[i]);
         }
         const auto fc = ctx.full_group.canonicalize(b, true, &ctx.coloring);

         // Conjugate h_group to the canonical image: U = g0 * H * g0^{-1} <= Stab_G(canon)
         const Permutation& g0 = fc.to_canonical;
         const Permutation g0_inv = invertPermutation(g0);
         std::vector<Permutation> full_stab_canon_gens;
         full_stab_canon_gens.reserve(fc.stab_gens.size());
         for ( std::size_t i = 0; i < fc.stab_gens.size(); ++i )
         {
            full_stab_canon_gens.push_back(composePermutations(g0, composePermutations(fc.stab_gens[i], g0_inv)));
         }
         PermutationGroup full_stab_canon(ctx.input.size(), full_stab_canon_gens);

         std::vector<Permutation> u_gens;
         const auto& h_gens = h_group.strongGenerators();
         u_gens.reserve(h_gens.size());
         for ( std::size_t i = 0; i < h_gens.size(); ++i )
         {
            u_gens.push_back(composePermutations(g0, composePermutations(h_gens[i], g0_inv)));
         }
         PermutationGroup u_group(ctx.input.size(), u_gens);

         // Only upgrade via full-G cache if coset expansion index is bounded (<= 4096).
         const std::vector<Permutation> coset_reps = full_stab_canon.rightCosetReps(u_group, 4096u);
         if ( !coset_reps.empty() )
         {
            bool hit = false;
            std::vector<FaceBitset> canon_orbits;
            {
               std::unique_lock<std::mutex> lk(ctx.cache.mtx);
               while ( true )
               {
                  const auto it = ctx.cache.table.find(fc.canonical);
                  if ( it != ctx.cache.table.end() )
                  {
                     hit = true;
                     canon_orbits = it->second;
                     break;
                  }
                  if ( ctx.cache.in_flight.find(fc.canonical) == ctx.cache.in_flight.end() )
                  {
                     ctx.cache.in_flight.insert(fc.canonical);
                     break;
                  }
                  ctx.cache.cv.wait(lk);
               }
            }

            if ( !hit )
            {
               struct InFlightGuard
               {
                  GlobalFaceCache& cache_ref;
                  FaceBitset key;
                  bool committed;
                  InFlightGuard(GlobalFaceCache& c, const FaceBitset& k)
                  :
                     cache_ref(c),
                     key(k),
                     committed(false)
                  {
                  }
                  ~InFlightGuard()
                  {
                     if ( !committed )
                     {
                        std::lock_guard<std::mutex> lk(cache_ref.mtx);
                        cache_ref.in_flight.erase(key);
                        cache_ref.cv.notify_all();
                     }
                  }
               } guard(ctx.cache, fc.canonical);

               std::vector<std::size_t> canon_verts;
               canon_verts.reserve(m);
               for ( std::size_t vi = 0; vi < ctx.input.size(); ++vi )
               {
                  if ( fc.canonical.test(vi) )
                  {
                     canon_verts.push_back(vi);
                  }
               }
               std::vector<std::size_t> canon_cols;
               std::vector<std::size_t> bpos;
               const std::size_t cr = findLinearBasis(ctx.input, canon_verts, ctx.all_cols, canon_cols, bpos);
               assert( cr == r );
               (void)cr;

               const auto solved = recADCore<Integer>(ctx, canon_verts, canon_cols, full_stab_canon,
                                                      depth, num_threads, nullptr, std::function<void(const Row<Integer>&)>());
               canon_orbits.reserve(solved.size());
               for ( std::size_t i = 0; i < solved.size(); ++i )
               {
                  canon_orbits.push_back(solved[i].bitset);
               }
               {
                  std::lock_guard<std::mutex> lk(ctx.cache.mtx);
                  ctx.cache.table.insert(std::make_pair(fc.canonical, canon_orbits));
                  ctx.cache.in_flight.erase(fc.canonical);
                  guard.committed = true;
               }
               ctx.cache.cv.notify_all();
            }

            std::unordered_set<FaceBitset, FaceBitsetHash> seen_h;
            std::vector<OrbitFacet<Integer>> out;
            out.reserve(canon_orbits.size() * coset_reps.size());
            for ( std::size_t ci = 0; ci < coset_reps.size(); ++ci )
            {
               const Permutation map_back = composePermutations(g0_inv, coset_reps[ci]);
               for ( std::size_t oi = 0; oi < canon_orbits.size(); ++oi )
               {
                  const FaceBitset e_bits = applyPermutation(map_back, canon_orbits[oi]);
                  const FaceBitset key = h_group.isTrivial()
                     ? e_bits
                     : h_group.canonicalize(e_bits, false, &ctx.coloring).canonical;
                  if ( seen_h.insert(key).second )
                  {
                     Row<Integer> f = ineqFromFacetBitset(ctx.input, v_idx, cols, e_bits);
                     out.push_back(OrbitFacet<Integer>(std::move(f), e_bits));
                  }
               }
            }
            return out;
         }
      }

      return recADCore(ctx, v_idx, cols, h_group, depth, num_threads, initial_seeds, on_root_orbit);
   }

   template <typename Integer>
   std::vector<OrbitFacet<Integer>> recADCore(
      RecADContext<Integer>& ctx,
      const std::vector<std::size_t>& v_idx,
      const std::vector<std::size_t>& cols,
      const PermutationGroup& h_group,
      const int depth,
      const int num_threads,
      const Matrix<Integer>* initial_seeds,
      const std::function<void(const Row<Integer>&)>& on_root_orbit)
   {
      const std::size_t m = v_idx.size();
      const std::size_t r = cols.size();

      // EXACT PYRAMID PEELING: collapse any k-fold pyramid P = pyr^k(A, Q) into its
      // apex-free base Q (dim r - k, m - k generators) while preserving 100% of symmetry h_group!
      // Skipped at depth 0 if on_root_orbit callback needs direct streaming? No: we can still
      // peel pyramids at depth 0 and invoke on_root_orbit on every emitted orbit facet!
      if ( m >= r + 3u && r >= 3u )
      {
         std::vector<std::size_t> dummy_cols;
         std::vector<std::size_t> bpos;
         if ( findLinearBasis(ctx.input, v_idx, cols, dummy_cols, bpos) == r )
         {
            std::vector<double> bmat(r * r, 0.0);
            std::vector<bool> in_b(m, false);
            bool dbl_ok = true;
            for ( std::size_t i = 0; i < r && dbl_ok; ++i )
            {
               in_b[bpos[i]] = true;
               const Row<Integer>& v = ctx.input[v_idx[bpos[i]]];
               for ( std::size_t c = 0; c < r; ++c )
               {
                  if ( !toDoubleSafe(v[cols[c]], bmat[i * r + c]) )
                  {
                     dbl_ok = false;
                     break;
                  }
               }
            }
            std::vector<std::size_t> extra_pos;
            extra_pos.reserve(m - r);
            for ( std::size_t i = 0; i < m; ++i )
            {
               if ( !in_b[i] )
               {
                  extra_pos.push_back(i);
               }
            }

            std::vector<double> binv;
            if ( dbl_ok && invertMatrixDouble(r, bmat, binv) )
            {
               // Preconvert extra rows to double for fast candidate screening
               std::vector<double> extra_dbl(extra_pos.size() * r, 0.0);
               for ( std::size_t ei = 0; ei < extra_pos.size() && dbl_ok; ++ei )
               {
                  const Row<Integer>& ev = ctx.input[v_idx[extra_pos[ei]]];
                  for ( std::size_t c = 0; c < r; ++c )
                  {
                     if ( !toDoubleSafe(ev[cols[c]], extra_dbl[ei * r + c]) )
                     {
                        dbl_ok = false;
                        break;
                     }
                  }
               }

               if ( dbl_ok )
               {
                  struct ApexInfo
                  {
                     std::size_t pos;
                     std::size_t vi;
                     Row<Integer> u; // u * v_a = s > 0, u * v_other = 0
                     Integer s;
                     ApexInfo(std::size_t p, std::size_t v, Row<Integer> uv, Integer sv)
                     :
                        pos(p),
                        vi(v),
                        u(std::move(uv)),
                        s(std::move(sv))
                     {
                     }
                  };
                  std::vector<ApexInfo> apexes;
                  std::vector<double> col_u(r, 0.0);
                  for ( std::size_t j = 0; j < r; ++j )
                  {
                     for ( std::size_t c = 0; c < r; ++c )
                     {
                        col_u[c] = binv[c * r + j];
                     }
                     bool cand = true;
                     for ( std::size_t ei = 0; ei < extra_pos.size(); ++ei )
                     {
                        double dot = 0.0;
                        const double* erow = &extra_dbl[ei * r];
                        for ( std::size_t c = 0; c < r; ++c )
                        {
                           dot += erow[c] * col_u[c];
                        }
                        if ( std::fabs(dot) > 1e-6 )
                        {
                           cand = false;
                           break;
                        }
                     }
                     if ( !cand )
                     {
                        continue;
                     }
                     Row<Integer> u_int;
                     if ( !rationalizeVector(col_u, u_int) )
                     {
                        continue;
                     }
                     Integer sj = dotProjected(u_int, ctx.input[v_idx[bpos[j]]], cols);
                     if ( sj == 0 )
                     {
                        continue;
                     }
                     if ( sj < 0 )
                     {
                        u_int *= Integer(-1);
                        sj = -sj;
                     }
                     bool exact_ok = true;
                     for ( std::size_t i = 0; i < m; ++i )
                     {
                        if ( i == bpos[j] )
                        {
                           continue;
                        }
                        if ( dotProjected(u_int, ctx.input[v_idx[i]], cols) != 0 )
                        {
                           exact_ok = false;
                           break;
                        }
                     }
                     if ( exact_ok )
                     {
                        normalizePrimitive(u_int);
                        sj = dotProjected(u_int, ctx.input[v_idx[bpos[j]]], cols);
                        apexes.push_back(ApexInfo(bpos[j], v_idx[bpos[j]], std::move(u_int), sj));
                     }
                  }

                  const std::size_t k = apexes.size();
                  if ( k >= 1u && r > k + 1u )
                  {
                     std::vector<bool> is_apex(m, false);
                     FaceBitset all_bits(ctx.input.size());
                     FaceBitset apex_bits(ctx.input.size());
                     for ( std::size_t i = 0; i < m; ++i )
                     {
                        all_bits.set(v_idx[i]);
                     }
                     for ( std::size_t ai = 0; ai < k; ++ai )
                     {
                        is_apex[apexes[ai].pos] = true;
                        apex_bits.set(apexes[ai].vi);
                     }

                     std::vector<std::size_t> base_verts;
                     base_verts.reserve(m - k);
                     for ( std::size_t i = 0; i < m; ++i )
                     {
                        if ( !is_apex[i] )
                        {
                           base_verts.push_back(v_idx[i]);
                        }
                     }

                     std::vector<std::size_t> base_cols;
                     std::vector<std::size_t> bpos2;
                     if ( findLinearBasis(ctx.input, base_verts, cols, base_cols, bpos2) == r - k )
                     {
                        // Project any root initial seeds that contain all apexes down to base_cols
                        Matrix<Integer> base_seeds;
                        if ( initial_seeds != nullptr )
                        {
                           for ( std::size_t si = 0; si < initial_seeds->size(); ++si )
                           {
                              const Row<Integer>& sf = (*initial_seeds)[si];
                              bool has_all_ap = true;
                              for ( std::size_t ai = 0; ai < k; ++ai )
                              {
                                 if ( dotProjected(sf, ctx.input[apexes[ai].vi], cols) != 0 )
                                 {
                                    has_all_ap = false;
                                    break;
                                 }
                              }
                              if ( has_all_ap )
                              {
                                 // Recompute facet in base_cols via its zero set on base_verts
                                 FaceBitset qb(ctx.input.size());
                                 std::size_t zc = 0;
                                 for ( std::size_t bi = 0; bi < base_verts.size(); ++bi )
                                 {
                                    if ( dotProjected(sf, ctx.input[base_verts[bi]], cols) == 0 )
                                    {
                                       qb.set(base_verts[bi]);
                                       ++zc;
                                    }
                                 }
                                 if ( zc >= r - k - 1u && zc < base_verts.size() )
                                 {
                                    base_seeds.push_back(ineqFromFacetBitset(ctx.input, base_verts, base_cols, qb));
                                 }
                              }
                           }
                        }

                        const Matrix<Integer>* seed_ptr = base_seeds.empty() ? nullptr : &base_seeds;
                        // Emit apex facets first if at root
                        std::vector<OrbitFacet<Integer>> orbits;
                        std::unordered_set<FaceBitset, FaceBitsetHash> seen_ap;
                        for ( std::size_t ai = 0; ai < k; ++ai )
                        {
                           FaceBitset fb = all_bits;
                           fb.clear(apexes[ai].vi);
                           const FaceBitset key = h_group.isTrivial()
                              ? fb
                              : h_group.canonicalize(fb, false, &ctx.coloring).canonical;
                           if ( seen_ap.insert(key).second )
                           {
                              Row<Integer> neg_u = Integer(-1) * apexes[ai].u;
                              normalizePrimitive(neg_u);
                              if ( on_root_orbit )
                              {
                                 on_root_orbit(neg_u);
                              }
                              orbits.push_back(OrbitFacet<Integer>(std::move(neg_u), fb));
                           }
                        }

                        auto liftRow = [&](const Row<Integer>& q_ineq, const FaceBitset& q_bits) -> Row<Integer>
                        {
                           try
                           {
                              Row<Integer> f(r, Integer(0));
                              std::size_t ci = 0;
                              for ( std::size_t pi = 0; pi < r; ++pi )
                              {
                                 if ( ci < base_cols.size() && cols[pi] == base_cols[ci] )
                                 {
                                    f[pi] = q_ineq[ci];
                                    ++ci;
                                 }
                              }
                              for ( std::size_t ai = 0; ai < k; ++ai )
                              {
                                 Integer t = dotProjected(f, ctx.input[apexes[ai].vi], cols);
                                 if ( t == 0 )
                                 {
                                    continue;
                                 }
                                 Integer s_a = apexes[ai].s;
                                 const Integer gt = algorithm::gcd(t, s_a);
                                 if ( gt > 1 )
                                 {
                                    t /= gt;
                                    s_a /= gt;
                                 }
                                 f *= s_a;
                                 f -= t * apexes[ai].u;
                                 normalizePrimitive(f);
                              }
                              return f;
                           }
                           catch ( const std::overflow_error& )
                           {
                              FaceBitset full_b = q_bits;
                              for ( std::size_t w = 0; w < full_b.words.size(); ++w )
                              {
                                 full_b.words[w] |= apex_bits.words[w];
                              }
                              return ineqFromFacetBitset(ctx.input, v_idx, cols, full_b);
                           }
                        };

                        std::function<void(const Row<Integer>&)> lifted_cb;
                        if ( on_root_orbit )
                        {
                           lifted_cb = [&](const Row<Integer>& q_ineq)
                           {
                              const FaceBitset qb = makeFaceBitset(ctx.input, base_verts, base_cols, q_ineq);
                              on_root_orbit(liftRow(q_ineq, qb));
                           };
                        }

                        const auto q_orbits = recAD(ctx, base_verts, base_cols, h_group, depth,
                                                    num_threads, seed_ptr, lifted_cb);
                        orbits.reserve(orbits.size() + q_orbits.size());
                        for ( std::size_t qi = 0; qi < q_orbits.size(); ++qi )
                        {
                           FaceBitset fb = q_orbits[qi].bitset;
                           for ( std::size_t w = 0; w < fb.words.size(); ++w )
                           {
                              fb.words[w] |= apex_bits.words[w];
                           }
                           Row<Integer> lifted = liftRow(q_orbits[qi].ineq, q_orbits[qi].bitset);
                           orbits.push_back(OrbitFacet<Integer>(std::move(lifted), std::move(fb)));
                        }
                        return orbits;
                     }
                  }
               }
            }
         }
      }

      // BASE CASE: Simplex, Circuit, 2D Gale, or symmetry-aware PANDA Double Description.
      const std::size_t eff_slack = effectiveDDSlack(r, h_group);
      const bool force_sampling_base = (ctx.sampling && depth > 0 && m <= ctx.sampling_cutoff);
      if ( r <= 2u || m <= r + eff_slack || force_sampling_base )
      {
         Matrix<Integer> all_facets = solveBaseCaseFacets(ctx.input, v_idx, cols, ctx.dd_order);
         std::vector<OrbitFacet<Integer>> orbits;
         if ( h_group.isTrivial() )
         {
            orbits.reserve(all_facets.size());
            for ( std::size_t i = 0; i < all_facets.size(); ++i )
            {
               normalizePrimitive(all_facets[i]);
               FaceBitset b = makeFaceBitset(ctx.input, v_idx, cols, all_facets[i]);
               if ( on_root_orbit )
               {
                  on_root_orbit(all_facets[i]);
               }
               orbits.push_back(OrbitFacet<Integer>(std::move(all_facets[i]), std::move(b)));
            }
         }
         else
         {
            std::unordered_set<FaceBitset, FaceBitsetHash> seen;
            for ( std::size_t i = 0; i < all_facets.size(); ++i )
            {
               normalizePrimitive(all_facets[i]);
               FaceBitset b = makeFaceBitset(ctx.input, v_idx, cols, all_facets[i]);
               const FaceBitset key = h_group.canonicalize(b, false, &ctx.coloring).canonical;
               if ( seen.insert(key).second )
               {
                  if ( on_root_orbit )
                  {
                     on_root_orbit(all_facets[i]);
                  }
                  orbits.push_back(OrbitFacet<Integer>(std::move(all_facets[i]), std::move(b)));
               }
            }
         }
         return orbits;
      }

      // RECURSIVE ADJACENCY DECOMPOSITION STEP (min-incidence priority queue + multi-level parallelism).
      struct QItem
      {
         std::size_t inc;
         std::size_t idx;
         bool operator>(const QItem& o) const noexcept
         {
            return (inc != o.inc) ? (inc > o.inc) : (idx > o.idx);
         }
      };

      std::vector<OrbitFacet<Integer>> orbits;
      std::priority_queue<QItem, std::vector<QItem>, std::greater<QItem>> pq;
      std::unordered_set<FaceBitset, FaceBitsetHash> seen;

      auto tryInsertPrecomp = [&](Row<Integer> f, const FaceBitset& b, const FaceBitset& key, const bool enqueue)
      {
         if ( seen.insert(key).second )
         {
            if ( on_root_orbit )
            {
               on_root_orbit(f);
            }
            const std::size_t id = orbits.size();
            const std::size_t inc = b.count();
            orbits.push_back(OrbitFacet<Integer>(std::move(f), b));
            if ( enqueue )
            {
               pq.push(QItem{inc, id});
            }
         }
      };

      auto tryInsert = [&](Row<Integer> f, const bool enqueue)
      {
         normalizePrimitive(f);
         const FaceBitset b = makeFaceBitset(ctx.input, v_idx, cols, f);
         const FaceBitset key = h_group.isTrivial()
            ? b
            : h_group.canonicalize(b, false, &ctx.coloring).canonical;
         tryInsertPrecomp(std::move(f), b, key, enqueue);
      };

      if ( initial_seeds != nullptr )
      {
         for ( std::size_t i = 0; i < initial_seeds->size(); ++i )
         {
            tryInsert((*initial_seeds)[i], true);
         }
      }
      if ( orbits.empty() )
      {
         Matrix<Integer> heur = findInitialFacets(ctx.input, v_idx, cols);
         for ( std::size_t i = 0; i < heur.size(); ++i )
         {
            tryInsert(std::move(heur[i]), true);
         }
      }
      if ( orbits.empty() )
      {
         // Fallback if heuristic produced no initial facet (e.g. degenerate/non-pointed cone).
         Matrix<Integer> all_facets = solveBaseCaseFacets(ctx.input, v_idx, cols, ctx.dd_order);
         for ( std::size_t i = 0; i < all_facets.size(); ++i )
         {
            tryInsert(std::move(all_facets[i]), false);
         }
         return orbits;
      }

      const bool enqueue_neighbors = (depth == 0 || !ctx.sampling);
      const bool release_popped = (depth == 0 && !ctx.retain_results);

      if ( num_threads <= 1 )
      {
         while ( !pq.empty() )
         {
            const QItem item = pq.top();
            pq.pop();
            Row<Integer> f_row = release_popped ? std::move(orbits[item.idx].ineq) : orbits[item.idx].ineq;
            FaceBitset f_bits = release_popped ? std::move(orbits[item.idx].bitset) : orbits[item.idx].bitset;
            if ( release_popped )
            {
               Row<Integer>().swap(orbits[item.idx].ineq);
               std::vector<std::uint64_t>().swap(orbits[item.idx].bitset.words);
            }

            std::vector<std::size_t> f_verts;
            f_verts.reserve(item.inc);
            for ( std::size_t i = 0; i < m; ++i )
            {
               if ( f_bits.test(v_idx[i]) )
               {
                  f_verts.push_back(v_idx[i]);
               }
            }
            std::vector<std::size_t> child_cols;
            std::vector<std::size_t> bpos;
            const std::size_t child_r = findLinearBasis(ctx.input, f_verts, cols, child_cols, bpos);
            if ( child_r != r - 1u )
            {
               continue;
            }

            PermutationGroup child_h;
            if ( !h_group.isTrivial() )
            {
               const auto stab_res = h_group.canonicalize(f_bits, true, &ctx.coloring);
               child_h = PermutationGroup(ctx.input.size(), stab_res.stab_gens);
            }
            else
            {
               child_h = PermutationGroup(ctx.input.size(), std::vector<Permutation>());
            }

            const auto ridge_orbits = recAD<Integer>(ctx, f_verts, child_cols, child_h,
                                                     depth + 1, 1, nullptr, std::function<void(const Row<Integer>&)>());

            std::vector<Integer> f_vals(m, Integer(0));
            for ( std::size_t i = 0; i < m; ++i )
            {
               f_vals[i] = dotProjected(f_row, ctx.input[v_idx[i]], cols);
            }
            for ( std::size_t ri = 0; ri < ridge_orbits.size(); ++ri )
            {
               tryInsert(rotateFacet(ctx.input, v_idx, cols, f_row, f_vals, child_cols, ridge_orbits[ri].ineq),
                         enqueue_neighbors);
            }
         }
         return orbits;
      }

      // Multi-level parallel worker pool: rotates and canonicalizes candidates outside q_mtx,
      // and hands all `num_threads` down to depth + 1 when the queue drains to a single hard face.
      std::mutex q_mtx;
      std::condition_variable q_cv;
      int active = 0;
      bool finished = false;
      std::exception_ptr w_exc = nullptr;

      auto worker = [&]()
      {
         try
         {
            while ( true )
            {
               Row<Integer> f_row;
               FaceBitset f_bits;
               std::size_t inc = 0;
               int sub_threads = 1;
               {
                  std::unique_lock<std::mutex> lk(q_mtx);
                  q_cv.wait(lk, [&]() { return !pq.empty() || finished || w_exc != nullptr; });
                  if ( w_exc != nullptr || (pq.empty() && finished) )
                  {
                     break;
                  }
                  if ( pq.empty() )
                  {
                     continue;
                  }
                  const QItem item = pq.top();
                  pq.pop();
                  if ( release_popped )
                  {
                     f_row = std::move(orbits[item.idx].ineq);
                     f_bits = std::move(orbits[item.idx].bitset);
                     Row<Integer>().swap(orbits[item.idx].ineq);
                     std::vector<std::uint64_t>().swap(orbits[item.idx].bitset.words);
                  }
                  else
                  {
                     f_row = orbits[item.idx].ineq;
                     f_bits = orbits[item.idx].bitset;
                  }
                  inc = item.inc;
                  ++active;
                  if ( pq.empty() && active == 1 && depth <= 2 && inc > (r - 1u) + 12u )
                  {
                     sub_threads = num_threads;
                  }
               }

               std::vector<std::size_t> f_verts;
               f_verts.reserve(inc);
               for ( std::size_t i = 0; i < m; ++i )
               {
                  if ( f_bits.test(v_idx[i]) )
                  {
                     f_verts.push_back(v_idx[i]);
                  }
               }
               std::vector<std::size_t> child_cols;
               std::vector<std::size_t> bpos;
               const std::size_t child_r = findLinearBasis(ctx.input, f_verts, cols, child_cols, bpos);

               struct CandAdj
               {
                  Row<Integer> f;
                  FaceBitset b;
                  FaceBitset key;
                  CandAdj(Row<Integer> fr, FaceBitset fb, FaceBitset fk)
                  :
                     f(std::move(fr)),
                     b(std::move(fb)),
                     key(std::move(fk))
                  {
                  }
               };
               std::vector<CandAdj> cands;
               if ( child_r == r - 1u )
               {
                  PermutationGroup child_h;
                  if ( !h_group.isTrivial() )
                  {
                     const auto stab_res = h_group.canonicalize(f_bits, true, &ctx.coloring);
                     child_h = PermutationGroup(ctx.input.size(), stab_res.stab_gens);
                  }
                  else
                  {
                     child_h = PermutationGroup(ctx.input.size(), std::vector<Permutation>());
                  }

                  const auto ridge_orbits = recAD<Integer>(ctx, f_verts, child_cols, child_h,
                                                           depth + 1, sub_threads, nullptr,
                                                           std::function<void(const Row<Integer>&)>());

                  std::vector<Integer> f_vals(m, Integer(0));
                  for ( std::size_t i = 0; i < m; ++i )
                  {
                     f_vals[i] = dotProjected(f_row, ctx.input[v_idx[i]], cols);
                  }
                  cands.reserve(ridge_orbits.size());
                  std::unordered_set<FaceBitset, FaceBitsetHash> local_seen;
                  for ( std::size_t ri = 0; ri < ridge_orbits.size(); ++ri )
                  {
                     Row<Integer> fa = rotateFacet(ctx.input, v_idx, cols, f_row, f_vals, child_cols, ridge_orbits[ri].ineq);
                     const FaceBitset b = makeFaceBitset(ctx.input, v_idx, cols, fa);
                     const FaceBitset key = h_group.isTrivial()
                        ? b
                        : h_group.canonicalize(b, false, &ctx.coloring).canonical;
                     if ( local_seen.insert(key).second )
                     {
                        cands.push_back(CandAdj(std::move(fa), b, key));
                     }
                  }
               }

               {
                  std::lock_guard<std::mutex> lk(q_mtx);
                  for ( std::size_t ci = 0; ci < cands.size(); ++ci )
                  {
                     tryInsertPrecomp(std::move(cands[ci].f), cands[ci].b, cands[ci].key, enqueue_neighbors);
                  }
                  --active;
                  if ( pq.empty() && active == 0 )
                  {
                     finished = true;
                  }
               }
               q_cv.notify_all();
            }
         }
         catch ( ... )
         {
            std::lock_guard<std::mutex> lk(q_mtx);
            if ( w_exc == nullptr )
            {
               w_exc = std::current_exception();
            }
            finished = true;
            q_cv.notify_all();
         }
      };

      std::vector<std::thread> ths;
      ths.reserve(static_cast<std::size_t>(num_threads));
      for ( int t = 0; t < num_threads; ++t )
      {
         ths.push_back(std::thread(worker));
      }
      for ( std::size_t t = 0; t < ths.size(); ++t )
      {
         ths[t].join();
      }
      if ( w_exc != nullptr )
      {
         std::rethrow_exception(w_exc);
      }
      return orbits;
   }

   template <typename Integer>
   Row<Integer> applyInputMap(const Map& m, const Row<Integer>& r, tag::facet)
   {
      // For facet enumeration, input rows are vertices/rays -> apply map with tag::vertex!
      return algorithm::apply(m, r, tag::vertex{});
   }

   template <typename Integer>
   Row<Integer> applyInputMap(const Map& m, const Row<Integer>& r, tag::vertex)
   {
      // For vertex enumeration, input rows are inequalities -> apply map with tag::facet!
      return algorithm::apply(m, r, tag::facet{});
   }

   template <typename Integer, typename TagType>
   bool extractPermutationGenerators(const Matrix<Integer>& input,
                                     const Maps& maps,
                                     const TagType tag,
                                     std::vector<Permutation>& out_gens)
   {
      out_gens.clear();
      if ( maps.empty() )
      {
         return true;
      }
      const std::size_t m = input.size();
      std::map<Row<Integer>, std::size_t> row_to_idx;
      for ( std::size_t i = 0; i < m; ++i )
      {
         Row<Integer> nr = input[i];
         normalizePrimitive(nr);
         if ( row_to_idx.find(nr) != row_to_idx.end() )
         {
            return false; // duplicate input rows -> fall back cleanly
         }
         row_to_idx.insert(std::make_pair(std::move(nr), i));
      }

      out_gens.reserve(maps.size());
      for ( std::size_t mi = 0; mi < maps.size(); ++mi )
      {
         Permutation p(m, 0u);
         std::vector<bool> seen(m, false);
         for ( std::size_t i = 0; i < m; ++i )
         {
            Row<Integer> img = applyInputMap(maps[mi], input[i], tag);
            normalizePrimitive(img);
            const auto it = row_to_idx.find(img);
            if ( it == row_to_idx.end() || seen[it->second] )
            {
               out_gens.clear();
               return false;
            }
            seen[it->second] = true;
            p[i] = static_cast<std::uint32_t>(it->second);
         }
         if ( !isIdentityPermutation(p) )
         {
            out_gens.push_back(std::move(p));
         }
      }
      return true;
   }

   template <typename Integer>
   Row<Integer> liftAndNormalizeOutput(const Row<Integer>& proj_row,
                                       const std::vector<std::size_t>& top_cols,
                                       const std::size_t full_dim,
                                       const Equations<Integer>& equations,
                                       tag::facet)
   {
      Row<Integer> full(full_dim, Integer(0));
      for ( std::size_t c = 0; c < top_cols.size(); ++c )
      {
         full[top_cols[c]] = proj_row[c];
      }
      if ( !equations.empty() )
      {
         full = algorithm::normalize(std::move(full), equations);
      }
      normalizePrimitive(full);
      return full;
   }

   template <typename Integer>
   Row<Integer> liftAndNormalizeOutput(const Row<Integer>& proj_row,
                                       const std::vector<std::size_t>& top_cols,
                                       const std::size_t full_dim,
                                       const Equations<Integer>&,
                                       tag::vertex)
   {
      Row<Integer> full(full_dim, Integer(0));
      for ( std::size_t c = 0; c < top_cols.size(); ++c )
      {
         full[top_cols[c]] = proj_row[c];
      }
      normalizePrimitive(full);
      return full;
   }
}

template <typename Integer, typename TagType>
Matrix<Integer> panda::algorithm::recursiveAdjacencyDecomposition(
   const Matrix<Integer>& input,
   const Maps& maps,
   const Matrix<Integer>& known_output,
   const Equations<Integer>& equations,
   const InputOrder dd_order,
   const int threads,
   const TagType tag,
   const std::function<void(const Row<Integer>&)>& on_new_class)
{
   return recursiveAdjacencyDecompositionWithOptions(
      input, maps, known_output, equations, dd_order, threads, tag, RecADOptions(), on_new_class);
}

template <typename Integer, typename TagType>
Matrix<Integer> panda::algorithm::recursiveAdjacencyDecompositionWithOptions(
   const Matrix<Integer>& input,
   const Maps& maps,
   const Matrix<Integer>& known_output,
   const Equations<Integer>& equations,
   const InputOrder dd_order,
   const int threads,
   const TagType tag,
   const RecADOptions& options,
   const std::function<void(const Row<Integer>&)>& on_new_class)
{
   if ( input.empty() || input.front().empty() )
   {
      return Matrix<Integer>();
   }

   const std::size_t m = input.size();
   const std::size_t full_dim = input.front().size();

   // Extract exact permutation group on input generators from PANDA Maps + any explicit permutations.
   std::vector<Permutation> perm_gens;
   const bool perm_ok = extractPermutationGenerators(input, maps, tag, perm_gens);
   if ( perm_ok && !options.extra_perm_gens.empty() )
   {
      for ( std::size_t gi = 0; gi < options.extra_perm_gens.size(); ++gi )
      {
         if ( options.extra_perm_gens[gi].size() == m &&
              !isIdentityPermutation(options.extra_perm_gens[gi]) )
         {
            perm_gens.push_back(options.extra_perm_gens[gi]);
         }
      }
   }
   if ( !perm_ok )
   {
      // Non-bijective maps on input rows: fall back to Double Description + PANDA classes.
      Matrix<Integer> all = algorithm::fourierMotzkinElimination(input, dd_order);
      if ( std::is_same<TagType, tag::facet>::value && !equations.empty() )
      {
         for ( std::size_t i = 0; i < all.size(); ++i )
         {
            all[i] = algorithm::normalize(std::move(all[i]), equations);
         }
         const Maps norm_maps = algorithm::normalize(maps, equations);
         all = algorithm::classes(std::move(all), norm_maps, tag);
      }
      else
      {
         all = algorithm::classes(std::move(all), maps, tag);
      }
      if ( on_new_class )
      {
         for ( std::size_t i = 0; i < all.size(); ++i )
         {
            on_new_class(all[i]);
         }
      }
      return all;
   }

   PermutationGroup full_group(m, perm_gens);
   const OrbitalColoring coloring = full_group.buildOrbitalColoring();

   std::vector<std::size_t> all_verts(m);
   for ( std::size_t i = 0; i < m; ++i )
   {
      all_verts[i] = i;
   }
   std::vector<std::size_t> all_cols(full_dim);
   for ( std::size_t i = 0; i < full_dim; ++i )
   {
      all_cols[i] = i;
   }

   std::vector<std::size_t> top_cols;
   std::vector<std::size_t> top_bpos;
   const std::size_t rank = findLinearBasis(input, all_verts, all_cols, top_cols, top_bpos);

   // Degenerate or tiny rank: solve directly via DD and reduce modulo full_group.
   if ( rank <= 2u )
   {
      Matrix<Integer> all = algorithm::fourierMotzkinElimination(input, dd_order);
      Matrix<Integer> out;
      std::unordered_set<FaceBitset, FaceBitsetHash> seen;
      for ( std::size_t i = 0; i < all.size(); ++i )
      {
         Row<Integer> r = std::move(all[i]);
         if ( std::is_same<TagType, tag::facet>::value && !equations.empty() )
         {
            r = algorithm::normalize(std::move(r), equations);
         }
         normalizePrimitive(r);
         FaceBitset b(m);
         for ( std::size_t vi = 0; vi < m; ++vi )
         {
            if ( dotProjected(r, input[vi], all_cols) == 0 )
            {
               b.set(vi);
            }
         }
         const FaceBitset key = full_group.isTrivial()
            ? b
            : full_group.canonicalize(b, false, &coloring).canonical;
         if ( seen.insert(key).second )
         {
            if ( on_new_class )
            {
               on_new_class(r);
            }
            out.push_back(std::move(r));
         }
      }
      return out;
   }

   // Convert any known_output rows into projected coordinates `top_cols`.
   Matrix<Integer> proj_seeds;
   if ( !known_output.empty() )
   {
      proj_seeds.reserve(known_output.size());
      for ( std::size_t ki = 0; ki < known_output.size(); ++ki )
      {
         const Row<Integer>& kr = known_output[ki];
         if ( kr.size() != full_dim )
         {
            continue;
         }
         FaceBitset kb(m);
         std::size_t zeros = 0;
         bool valid = true;
         for ( std::size_t vi = 0; vi < m; ++vi )
         {
            const Integer val = dotProjected(kr, input[vi], all_cols);
            if ( val > 0 )
            {
               valid = false;
               break;
            }
            if ( val == 0 )
            {
               kb.set(vi);
               ++zeros;
            }
         }
         if ( valid && zeros >= rank - 1u && zeros < m )
         {
            if ( rank == full_dim )
            {
               Row<Integer> pr = kr;
               normalizePrimitive(pr);
               proj_seeds.push_back(std::move(pr));
            }
            else
            {
               proj_seeds.push_back(ineqFromFacetBitset(input, all_verts, top_cols, kb));
            }
         }
      }
   }

   RecADContext<Integer> ctx(input,
                             full_group,
                             coloring,
                             dd_order,
                             options.sampling,
                             options.sampling_cutoff,
                             options.retain_results);
   const int eff_threads = (threads > 0) ? threads : 1;

   std::mutex out_mtx;
   Matrix<Integer> results;
   std::function<void(const Row<Integer>&)> root_cb = [&](const Row<Integer>& proj_row)
   {
      Row<Integer> full_row = liftAndNormalizeOutput(proj_row, top_cols, full_dim, equations, tag);
      if ( isTrivialHomogenizationRow(full_row) )
      {
         return;
      }
      std::lock_guard<std::mutex> lk(out_mtx);
      if ( on_new_class )
      {
         on_new_class(full_row);
      }
      if ( options.retain_results )
      {
         results.push_back(std::move(full_row));
      }
   };

   const Matrix<Integer>* seed_ptr = proj_seeds.empty() ? nullptr : &proj_seeds;
   recAD(ctx, all_verts, top_cols, full_group, 0, eff_threads, seed_ptr, root_cb);
   return results;
}
