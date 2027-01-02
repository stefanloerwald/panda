
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#define COMPILE_TEMPLATE_ALGORITHM_AUTO_SYMMETRY
#include "algorithm_auto_symmetry.h"
#undef COMPILE_TEMPLATE_ALGORITHM_AUTO_SYMMETRY

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <map>
#include <queue>
#include <utility>
#include <vector>

#include "algorithm_integer_operations.h"
#include "big_integer.h"
#include "safe_integer.h"

using namespace panda;
using namespace panda::algorithm;

namespace
{
   constexpr std::size_t MAX_AUTO_SYMMETRY_ROWS = 512u;
   constexpr std::size_t MAX_SEARCH_NODES = 20000u;

   template <typename Integer>
   BigInteger toBigElem(const Integer& x)
   {
      return BigInteger(x);
   }

   BigInteger toBigElem(const SafeInteger& x)
   {
      const SafeInteger base(1000000000);
      const SafeInteger q = x / base;
      const int r = static_cast<int>(x % base);
      if ( q == 0 )
      {
         return BigInteger(r);
      }
      return toBigElem(q) * BigInteger(1000000000) + BigInteger(r);
   }

   template <typename Integer>
   Matrix<BigInteger> toBigMatrix(const Matrix<Integer>& m)
   {
      Matrix<BigInteger> out;
      out.reserve(m.size());
      for ( std::size_t i = 0; i < m.size(); ++i )
      {
         Row<BigInteger> row;
         row.reserve(m[i].size());
         for ( std::size_t j = 0; j < m[i].size(); ++j )
         {
            row.push_back(toBigElem(m[i][j]));
         }
         out.push_back(std::move(row));
      }
      return out;
   }

   template <>
   Matrix<BigInteger> toBigMatrix<BigInteger>(const Matrix<BigInteger>& m)
   {
      return m;
   }

   void normalizePrimitiveBig(Row<BigInteger>& r)
   {
      BigInteger g(0);
      for ( std::size_t i = 0; i < r.size(); ++i )
      {
         if ( r[i] != 0 )
         {
            g = (g == 0) ? abs(r[i]) : algorithm::gcd(g, r[i]);
            if ( g == 1 )
            {
               return;
            }
         }
      }
      if ( g > 1 )
      {
         for ( std::size_t i = 0; i < r.size(); ++i )
         {
            r[i] /= g;
         }
      }
   }

   bool isAllZeroBig(const Row<BigInteger>& r)
   {
      for ( std::size_t i = 0; i < r.size(); ++i )
      {
         if ( r[i] != 0 )
         {
            return false;
         }
      }
      return true;
   }

   bool prepareNormalizedVectors(const Matrix<BigInteger>& raw,
                                 tag::facet,
                                 Matrix<BigInteger>& out_u,
                                 std::vector<std::uint32_t>& out_init_col)
   {
      const std::size_t m = raw.size();
      const std::size_t d = raw.front().size();
      out_u.assign(m, Row<BigInteger>(d, BigInteger(0)));
      out_init_col.assign(m, 0u);

      std::map<Row<BigInteger>, std::size_t> seen;
      BigInteger lcm_w(1);
      for ( std::size_t i = 0; i < m; ++i )
      {
         if ( raw[i].size() != d )
         {
            return false;
         }
         Row<BigInteger> r = raw[i];
         normalizePrimitiveBig(r);
         if ( isAllZeroBig(r) || r.back() < 0 )
         {
            return false;
         }
         if ( seen.find(r) != seen.end() )
         {
            return false;
         }
         seen.insert(std::make_pair(r, i));
         if ( r.back() > 0 )
         {
            lcm_w = algorithm::lcm(lcm_w, r.back());
         }
         out_u[i] = std::move(r);
      }

      for ( std::size_t i = 0; i < m; ++i )
      {
         if ( out_u[i].back() > 0 )
         {
            const BigInteger scale = lcm_w / out_u[i].back();
            if ( scale > 1 )
            {
               for ( std::size_t c = 0; c < d; ++c )
               {
                  out_u[i][c] *= scale;
               }
            }
            out_init_col[i] = 1u;
         }
         else
         {
            out_init_col[i] = 2u;
         }
      }
      return true;
   }

   bool prepareNormalizedVectors(const Matrix<BigInteger>& raw,
                                 tag::vertex,
                                 Matrix<BigInteger>& out_u,
                                 std::vector<std::uint32_t>& out_init_col)
   {
      const std::size_t m = raw.size();
      const std::size_t d = raw.front().size();
      out_u.clear();
      out_u.reserve(m + 1u);
      out_init_col.clear();
      out_init_col.reserve(m + 1u);

      Row<BigInteger> hom_anchor(d, BigInteger(0));
      hom_anchor[d - 1u] = BigInteger(-1);

      std::map<Row<BigInteger>, std::size_t> seen;
      bool saw_anchor = false;
      for ( std::size_t i = 0; i < m; ++i )
      {
         if ( raw[i].size() != d )
         {
            return false;
         }
         Row<BigInteger> r = raw[i];
         normalizePrimitiveBig(r);
         if ( isAllZeroBig(r) )
         {
            return false;
         }
         if ( seen.find(r) != seen.end() )
         {
            return false;
         }
         seen.insert(std::make_pair(r, i));
         if ( r == hom_anchor )
         {
            saw_anchor = true;
            out_init_col.push_back(2u);
         }
         else
         {
            out_init_col.push_back(1u);
         }
         out_u.push_back(std::move(r));
      }

      if ( !saw_anchor )
      {
         out_u.push_back(std::move(hom_anchor));
         out_init_col.push_back(2u);
      }
      return true;
   }

   /// Exact fraction-free rank, column basis `cols`, row basis `row_basis`, and scaled inverse
   /// `adj_B` + `det_B > 0` satisfying `adj_B * U_B = det_B * I_r`.
   struct ExactBasisInverse
   {
      std::vector<std::size_t> cols;
      std::vector<std::size_t> row_basis;
      Matrix<BigInteger> u_proj;
      Matrix<BigInteger> adj_b;
      BigInteger det_b;

      ExactBasisInverse()
      :
         cols(),
         row_basis(),
         u_proj(),
         adj_b(),
         det_b(1)
      {
      }
   };

   bool computeExactBasisAndInverse(const Matrix<BigInteger>& full_u, ExactBasisInverse& out)
   {
      const std::size_t n = full_u.size();
      const std::size_t d = full_u.front().size();

      // Step 1: Find independent column basis `cols` and `row_basis` via fraction-free elimination.
      Matrix<BigInteger> work = full_u;
      std::vector<std::size_t> row_perm(n);
      for ( std::size_t i = 0; i < n; ++i )
      {
         row_perm[i] = i;
      }

      out.cols.clear();
      out.row_basis.clear();
      std::size_t rank = 0;
      for ( std::size_t c = 0; c < d && rank < n; ++c )
      {
         std::size_t piv = n;
         for ( std::size_t r = rank; r < n; ++r )
         {
            if ( work[r][c] != 0 )
            {
               piv = r;
               break;
            }
         }
         if ( piv == n )
         {
            continue;
         }
         if ( piv != rank )
         {
            work[rank].swap(work[piv]);
            std::swap(row_perm[rank], row_perm[piv]);
         }
         out.cols.push_back(c);
         out.row_basis.push_back(row_perm[rank]);

         const BigInteger pval = work[rank][c];
         for ( std::size_t r = rank + 1u; r < n; ++r )
         {
            if ( work[r][c] != 0 )
            {
               const BigInteger rval = work[r][c];
               const BigInteger g = algorithm::gcd(pval, rval);
               const BigInteger mul_r = pval / g;
               const BigInteger mul_p = rval / g;
               for ( std::size_t j = c; j < d; ++j )
               {
                  work[r][j] = work[r][j] * mul_r - work[rank][j] * mul_p;
               }
               normalizePrimitiveBig(work[r]);
            }
         }
         ++rank;
      }

      if ( rank == 0u )
      {
         return false;
      }

      // Project all N rows onto `out.cols`.
      out.u_proj.assign(n, Row<BigInteger>(rank, BigInteger(0)));
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t c = 0; c < rank; ++c )
         {
            out.u_proj[i][c] = full_u[i][out.cols[c]];
         }
      }

      // Step 2: Compute scaled integer inverse `adj_b` and `det_b > 0` of U_B (rank x rank).
      Matrix<BigInteger> aug(rank, Row<BigInteger>(2u * rank, BigInteger(0)));
      for ( std::size_t r = 0; r < rank; ++r )
      {
         const Row<BigInteger>& src = out.u_proj[out.row_basis[r]];
         for ( std::size_t c = 0; c < rank; ++c )
         {
            aug[r][c] = src[c];
         }
         aug[r][rank + r] = BigInteger(1);
      }

      for ( std::size_t col = 0; col < rank; ++col )
      {
         std::size_t piv = rank;
         for ( std::size_t r = col; r < rank; ++r )
         {
            if ( aug[r][col] != 0 )
            {
               piv = r;
               break;
            }
         }
         if ( piv == rank )
         {
            return false;
         }
         if ( piv != col )
         {
            aug[col].swap(aug[piv]);
         }
         if ( aug[col][col] < 0 )
         {
            for ( std::size_t j = col; j < 2u * rank; ++j )
            {
               aug[col][j] = -aug[col][j];
            }
         }
         const BigInteger pval = aug[col][col];
         for ( std::size_t r = 0; r < rank; ++r )
         {
            if ( r != col && aug[r][col] != 0 )
            {
               const BigInteger rval = aug[r][col];
               const BigInteger g = algorithm::gcd(pval, rval);
               const BigInteger mul_r = pval / g;
               const BigInteger mul_p = rval / g;
               for ( std::size_t j = 0; j < 2u * rank; ++j )
               {
                  aug[r][j] = aug[r][j] * mul_r - aug[col][j] * mul_p;
               }
               normalizePrimitiveBig(aug[r]);
            }
         }
      }

      BigInteger lcm_diag(1);
      for ( std::size_t r = 0; r < rank; ++r )
      {
         if ( aug[r][r] < 0 )
         {
            for ( std::size_t j = 0; j < 2u * rank; ++j )
            {
               aug[r][j] = -aug[r][j];
            }
         }
         lcm_diag = algorithm::lcm(lcm_diag, aug[r][r]);
      }

      out.adj_b.assign(rank, Row<BigInteger>(rank, BigInteger(0)));
      BigInteger all_g = lcm_diag;
      for ( std::size_t r = 0; r < rank; ++r )
      {
         const BigInteger scale = lcm_diag / aug[r][r];
         for ( std::size_t c = 0; c < rank; ++c )
         {
            out.adj_b[r][c] = aug[r][rank + c] * scale;
            if ( out.adj_b[r][c] != 0 )
            {
               all_g = algorithm::gcd(all_g, out.adj_b[r][c]);
            }
         }
      }
      if ( all_g > 1 )
      {
         out.det_b = lcm_diag / all_g;
         for ( std::size_t r = 0; r < rank; ++r )
         {
            for ( std::size_t c = 0; c < rank; ++c )
            {
               out.adj_b[r][c] /= all_g;
            }
         }
      }
      else
      {
         out.det_b = lcm_diag;
      }
      return true;
   }

   /// Modular arithmetic over 31-bit primes using standard std::int64_t arithmetic.
   std::int64_t modPow(std::int64_t base, std::int64_t exp, const std::int64_t mod) noexcept
   {
      std::int64_t res = 1;
      base %= mod;
      if ( base < 0 )
      {
         base += mod;
      }
      while ( exp > 0 )
      {
         if ( (exp & 1) != 0 )
         {
            res = (res * base) % mod;
         }
         base = (base * base) % mod;
         exp >>= 1;
      }
      return res;
   }

   std::int64_t bigModPrime(const BigInteger& x, const std::int64_t p)
   {
      const int rem = static_cast<int>(x % BigInteger(static_cast<int>(p)));
      return (rem < 0) ? (static_cast<std::int64_t>(rem) + p) : static_cast<std::int64_t>(rem);
   }

   /// Compute W_mod[i * N + j] = u_i^T (U^T U)^{-1} u_j mod p for a 31-bit prime p.
   /// Returns false if U^T U is singular mod p.
   bool computeModularProjectiveGram(const Matrix<BigInteger>& u_proj,
                                     const std::int64_t p,
                                     std::vector<std::uint32_t>& w_mod)
   {
      const std::size_t n = u_proj.size();
      const std::size_t r = u_proj.front().size();
      std::vector<std::int64_t> um(n * r, 0);
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t c = 0; c < r; ++c )
         {
            um[i * r + c] = bigModPrime(u_proj[i][c], p);
         }
      }

      // Q = U^T U mod p (r x r)
      std::vector<std::int64_t> aug(r * 2u * r, 0);
      for ( std::size_t c1 = 0; c1 < r; ++c1 )
      {
         for ( std::size_t c2 = c1; c2 < r; ++c2 )
         {
            std::int64_t acc = 0;
            for ( std::size_t i = 0; i < n; ++i )
            {
               acc = (acc + um[i * r + c1] * um[i * r + c2]) % p;
            }
            aug[c1 * (2u * r) + c2] = acc;
            aug[c2 * (2u * r) + c1] = acc;
         }
         aug[c1 * (2u * r) + (r + c1)] = 1;
      }

      // Invert Q mod p via Gauss-Jordan
      for ( std::size_t col = 0; col < r; ++col )
      {
         std::size_t piv = r;
         for ( std::size_t row = col; row < r; ++row )
         {
            if ( aug[row * (2u * r) + col] != 0 )
            {
               piv = row;
               break;
            }
         }
         if ( piv == r )
         {
            return false;
         }
         if ( piv != col )
         {
            for ( std::size_t j = 0; j < 2u * r; ++j )
            {
               std::swap(aug[col * (2u * r) + j], aug[piv * (2u * r) + j]);
            }
         }
         const std::int64_t inv_piv = modPow(aug[col * (2u * r) + col], p - 2, p);
         for ( std::size_t j = col; j < 2u * r; ++j )
         {
            aug[col * (2u * r) + j] = (aug[col * (2u * r) + j] * inv_piv) % p;
         }
         for ( std::size_t row = 0; row < r; ++row )
         {
            if ( row != col )
            {
               const std::int64_t factor = aug[row * (2u * r) + col];
               if ( factor != 0 )
               {
                  for ( std::size_t j = col; j < 2u * r; ++j )
                  {
                     std::int64_t v = aug[row * (2u * r) + j] - (factor * aug[col * (2u * r) + j]) % p;
                     if ( v < 0 )
                     {
                        v += p;
                     }
                     aug[row * (2u * r) + j] = v;
                  }
               }
            }
         }
      }

      // Y = U * Q^{-1} mod p (n x r)
      std::vector<std::int64_t> ym(n * r, 0);
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t c = 0; c < r; ++c )
         {
            std::int64_t acc = 0;
            for ( std::size_t k = 0; k < r; ++k )
            {
               acc = (acc + um[i * r + k] * aug[k * (2u * r) + (r + c)]) % p;
            }
            ym[i * r + c] = acc;
         }
      }

      // W_{ij} = (U_i . Y_j) mod p (symmetric n x n)
      w_mod.assign(n * n, 0u);
      for ( std::size_t i = 0; i < n; ++i )
      {
         for ( std::size_t j = i; j < n; ++j )
         {
            std::int64_t acc = 0;
            for ( std::size_t c = 0; c < r; ++c )
            {
               acc = (acc + um[i * r + c] * ym[j * r + c]) % p;
            }
            const std::uint32_t val = static_cast<std::uint32_t>(acc);
            w_mod[i * n + j] = val;
            w_mod[j * n + i] = val;
         }
      }
      return true;
   }

   /// Exact BigInteger linear-map certifier: verifies that `pi` extends U_B -> U_{pi(B)}
   /// to a linear bijection mapping u_i -> u_{pi(i)} for every 0 <= i < N.
   bool certifyLinearAutomorphism(const ExactBasisInverse& eb,
                                  const std::vector<std::uint32_t>& init_col,
                                  const Permutation& pi)
   {
      const std::size_t n = eb.u_proj.size();
      const std::size_t r = eb.cols.size();
      if ( pi.size() != n )
      {
         return false;
      }
      for ( std::size_t i = 0; i < n; ++i )
      {
         if ( init_col[pi[i]] != init_col[i] )
         {
            return false;
         }
      }

      // M = adj_b * U_{pi(B)} (r x r), satisfying u_i * M == det_b * u_{pi(i)} for all i.
      Matrix<BigInteger> m_scaled(r, Row<BigInteger>(r, BigInteger(0)));
      for ( std::size_t row = 0; row < r; ++row )
      {
         for ( std::size_t col = 0; col < r; ++col )
         {
            BigInteger acc(0);
            for ( std::size_t k = 0; k < r; ++k )
            {
               const std::size_t img_idx = static_cast<std::size_t>(pi[eb.row_basis[k]]);
               acc += eb.adj_b[row][k] * eb.u_proj[img_idx][col];
            }
            m_scaled[row][col] = std::move(acc);
         }
      }

      for ( std::size_t i = 0; i < n; ++i )
      {
         const Row<BigInteger>& ui = eb.u_proj[i];
         const Row<BigInteger>& upi = eb.u_proj[static_cast<std::size_t>(pi[i])];
         for ( std::size_t col = 0; col < r; ++col )
         {
            BigInteger lhs(0);
            for ( std::size_t k = 0; k < r; ++k )
            {
               lhs += ui[k] * m_scaled[k][col];
            }
            if ( lhs != eb.det_b * upi[col] )
            {
               return false;
            }
         }
      }
      return true;
   }

   /// Exact deterministic 1-WL partition refinement over an edge-colored complete graph.
   /// Produces canonical color ranks in `0 .. num_colors - 1` and optionally records/checks
   /// a refinement trace against the identity reference path.
   std::size_t refineColoring(const std::size_t n,
                              const std::vector<std::uint32_t>& edge_col,
                              std::vector<std::uint32_t>& col,
                              std::vector<std::uint64_t>* trace_out,
                              const std::vector<std::uint64_t>* trace_expect,
                              bool& trace_ok)
   {
      trace_ok = true;
      // Canonicalize initial color IDs to consecutive 0 .. num_colors - 1
      std::vector<std::pair<std::uint32_t, std::uint32_t>> order(n);
      for ( std::size_t v = 0; v < n; ++v )
      {
         order[v] = std::make_pair(col[v], static_cast<std::uint32_t>(v));
      }
      std::sort(order.begin(), order.end());

      std::size_t num_colors = 0;
      for ( std::size_t i = 0; i < n; )
      {
         std::size_t j = i + 1u;
         while ( j < n && order[j].first == order[i].first )
         {
            ++j;
         }
         for ( std::size_t k = i; k < j; ++k )
         {
            col[order[k].second] = static_cast<std::uint32_t>(num_colors);
         }
         ++num_colors;
         i = j;
      }

      std::size_t trace_pos = 0;
      auto emitTrace = [&](const std::uint64_t token) -> bool
      {
         if ( trace_out != nullptr )
         {
            trace_out->push_back(token);
         }
         if ( trace_expect != nullptr )
         {
            if ( trace_pos >= trace_expect->size() || (*trace_expect)[trace_pos] != token )
            {
               trace_ok = false;
               return false;
            }
            ++trace_pos;
         }
         return true;
      };

      if ( !emitTrace(static_cast<std::uint64_t>(num_colors)) )
      {
         return num_colors;
      }

      while ( num_colors < n )
      {
         bool any_split = false;
         // Build current cells 0 .. num_colors - 1
         std::vector<std::vector<std::uint32_t>> cells(num_colors);
         for ( std::size_t v = 0; v < n; ++v )
         {
            cells[col[v]].push_back(static_cast<std::uint32_t>(v));
         }

         std::vector<std::uint32_t> next_col(n, 0u);
         std::size_t next_num_colors = 0;

         for ( std::size_t c = 0; c < num_colors; ++c )
         {
            const std::vector<std::uint32_t>& cell = cells[c];
            if ( cell.size() == 1u )
            {
               next_col[cell[0]] = static_cast<std::uint32_t>(next_num_colors++);
               if ( !emitTrace(1ULL) )
               {
                  return next_num_colors;
               }
               continue;
            }

            // Build exact canonical neighbor signature for each vertex in `cell`
            struct VtxSig
            {
               std::vector<std::uint32_t> sig;
               std::uint32_t v;
               VtxSig() : sig(), v(0u) {}
               bool operator<(const VtxSig& o) const
               {
                  return sig < o.sig;
               }
            };
            std::vector<VtxSig> sigs(cell.size());
            for ( std::size_t ci = 0; ci < cell.size(); ++ci )
            {
               const std::uint32_t v = cell[ci];
               sigs[ci].v = v;
               sigs[ci].sig.reserve(n);
               for ( std::size_t s = 0; s < num_colors; ++s )
               {
                  const std::vector<std::uint32_t>& sp = cells[s];
                  const std::size_t start = sigs[ci].sig.size();
                  for ( std::size_t si = 0; si < sp.size(); ++si )
                  {
                     sigs[ci].sig.push_back(edge_col[static_cast<std::size_t>(v) * n + sp[si]]);
                  }
                  if ( sp.size() > 1u )
                  {
                     std::sort(sigs[ci].sig.begin() + static_cast<std::ptrdiff_t>(start),
                               sigs[ci].sig.end());
                  }
               }
            }
            std::sort(sigs.begin(), sigs.end());

            for ( std::size_t i = 0; i < sigs.size(); )
            {
               std::size_t j = i + 1u;
               while ( j < sigs.size() && sigs[j].sig == sigs[i].sig )
               {
                  ++j;
               }
               if ( j - i < sigs.size() )
               {
                  any_split = true;
               }
               // Mix exact signature values + group size into trace token so mismatched
               // edge colors prune immediately on the branch!
               std::uint64_t sig_hash = static_cast<std::uint64_t>(j - i) * 0x9e3779b97f4a7c15ULL;
               for ( std::size_t k = 0; k < sigs[i].sig.size(); ++k )
               {
                  sig_hash ^= static_cast<std::uint64_t>(sigs[i].sig[k]) + 0x9e3779b97f4a7c15ULL + (sig_hash << 6u) + (sig_hash >> 2u);
               }
               if ( !emitTrace(sig_hash) )
               {
                  return next_num_colors;
               }
               for ( std::size_t k = i; k < j; ++k )
               {
                  next_col[sigs[k].v] = static_cast<std::uint32_t>(next_num_colors);
               }
               ++next_num_colors;
               i = j;
            }
         }

         col.swap(next_col);
         num_colors = next_num_colors;
         if ( !any_split )
         {
            break;
         }
      }

      if ( trace_expect != nullptr && trace_pos != trace_expect->size() )
      {
         trace_ok = false;
      }
      return num_colors;
   }

   std::uint32_t pickTargetColor(const std::size_t n,
                                 const std::size_t num_colors,
                                 const std::vector<std::uint32_t>& col)
   {
      std::vector<std::size_t> counts(num_colors, 0u);
      for ( std::size_t v = 0; v < n; ++v )
      {
         ++counts[col[v]];
      }
      std::uint32_t best_c = 0u;
      std::size_t best_sz = n + 1u;
      for ( std::size_t c = 0; c < num_colors; ++c )
      {
         if ( counts[c] >= 2u && counts[c] < best_sz )
         {
            best_sz = counts[c];
            best_c = static_cast<std::uint32_t>(c);
            if ( best_sz == 2u )
            {
               break;
            }
         }
      }
      return best_c;
   }

   std::vector<std::uint32_t> individualizeVertex(const std::size_t n,
                                                  const std::vector<std::uint32_t>& col,
                                                  const std::uint32_t target_c,
                                                  const std::uint32_t chosen_v)
   {
      std::vector<std::uint32_t> out(n, 0u);
      for ( std::size_t v = 0; v < n; ++v )
      {
         if ( v == static_cast<std::size_t>(chosen_v) )
         {
            out[v] = target_c;
         }
         else if ( col[v] < target_c )
         {
            out[v] = col[v];
         }
         else
         {
            out[v] = col[v] + 1u;
         }
      }
      return out;
   }

   struct RefLevel
   {
      std::uint32_t target_color;
      std::uint32_t base_vertex;
      std::vector<std::uint64_t> trace;

      RefLevel()
      :
         target_color(0u),
         base_vertex(0u),
         trace()
      {
      }
   };

   /// Check if `v` is in the orbit of `u` under the point stabilizer of `fixed_prefix`
   /// generated by those strong generators of `known_group` that fix `fixed_prefix`.
   bool inKnownStabilizerOrbit(const std::size_t n,
                               const std::vector<Permutation>& gens,
                               const std::vector<std::uint32_t>& fixed_prefix,
                               const std::uint32_t u,
                               const std::uint32_t v)
   {
      if ( u == v )
      {
         return true;
      }
      std::vector<const Permutation*> stab_gens;
      for ( std::size_t gi = 0; gi < gens.size(); ++gi )
      {
         bool fixes_all = true;
         for ( std::size_t fi = 0; fi < fixed_prefix.size(); ++fi )
         {
            const std::uint32_t bp = fixed_prefix[fi];
            if ( gens[gi][bp] != bp )
            {
               fixes_all = false;
               break;
            }
         }
         if ( fixes_all )
         {
            stab_gens.push_back(&gens[gi]);
         }
      }
      if ( stab_gens.empty() )
      {
         return false;
      }
      std::vector<bool> vis(n, false);
      std::queue<std::uint32_t> q;
      vis[u] = true;
      q.push(u);
      while ( !q.empty() )
      {
         const std::uint32_t cur = q.front();
         q.pop();
         for ( std::size_t si = 0; si < stab_gens.size(); ++si )
         {
            const std::uint32_t nxt = (*stab_gens[si])[cur];
            if ( nxt == v )
            {
               return true;
            }
            if ( !vis[nxt] )
            {
               vis[nxt] = true;
               q.push(nxt);
            }
         }
      }
      return false;
   }

   struct SearchState
   {
      const std::size_t n;
      const ExactBasisInverse& eb;
      const std::vector<std::uint32_t>& init_col;
      const std::vector<std::uint32_t>& edge_col;
      const std::vector<RefLevel>& ref_levels;
      const std::vector<std::uint32_t>& ref_leaf_col;
      std::vector<Permutation> found_gens;
      PermutationGroup known_group;
      std::size_t nodes_visited;

      SearchState(const std::size_t n_in,
                  const ExactBasisInverse& eb_in,
                  const std::vector<std::uint32_t>& init_col_in,
                  const std::vector<std::uint32_t>& edge_col_in,
                  const std::vector<RefLevel>& ref_levels_in,
                  const std::vector<std::uint32_t>& ref_leaf_col_in)
      :
         n(n_in),
         eb(eb_in),
         init_col(init_col_in),
         edge_col(edge_col_in),
         ref_levels(ref_levels_in),
         ref_leaf_col(ref_leaf_col_in),
         found_gens(),
         known_group(n_in, std::vector<Permutation>()),
         nodes_visited(0u)
      {
      }
   };

   /// Returns true if a new certified automorphism was discovered in this subtree
   /// (enabling Sims coset early return back to the identity spine).
   bool backtrackAut(SearchState& st,
                     const std::size_t level,
                     const std::vector<std::uint32_t>& col,
                     const bool on_identity_spine)
   {
      if ( st.nodes_visited >= MAX_SEARCH_NODES )
      {
         return false;
      }
      ++st.nodes_visited;

      if ( level == st.ref_levels.size() )
      {
         if ( on_identity_spine )
         {
            return false;
         }
         // Discrete leaf: reconstruct candidate bijection `pi` from `col[pi[v]] == ref_leaf_col[v]`
         std::vector<std::uint32_t> inv_col(st.n, 0u);
         for ( std::size_t v = 0; v < st.n; ++v )
         {
            inv_col[col[v]] = static_cast<std::uint32_t>(v);
         }
         Permutation pi(st.n, 0u);
         for ( std::size_t v = 0; v < st.n; ++v )
         {
            pi[v] = inv_col[st.ref_leaf_col[v]];
         }
         if ( isIdentityPermutation(pi) || st.known_group.contains(pi) )
         {
            return false;
         }
         if ( !certifyLinearAutomorphism(st.eb, st.init_col, pi) )
         {
            return false;
         }
         st.found_gens.push_back(pi);
         st.known_group = PermutationGroup(st.n, st.found_gens);
         return true;
      }

      const RefLevel& rl = st.ref_levels[level];
      std::vector<std::uint32_t> candidates;
      for ( std::size_t v = 0; v < st.n; ++v )
      {
         if ( col[v] == rl.target_color )
         {
            candidates.push_back(static_cast<std::uint32_t>(v));
         }
      }

      if ( on_identity_spine )
      {
         // 1. Explore the identity base branch `v == rl.base_vertex` FIRST so the full
         //    point stabilizer Stab_G(b_0, ..., b_level) is generated before coset branches.
         {
            std::vector<std::uint32_t> next_col = individualizeVertex(st.n, col, rl.target_color, rl.base_vertex);
            bool trace_ok = true;
            refineColoring(st.n, st.edge_col, next_col, nullptr, &rl.trace, trace_ok);
            if ( trace_ok )
            {
               (void)backtrackAut(st, level + 1u, next_col, true);
            }
         }

         std::vector<std::uint32_t> fixed_prefix;
         fixed_prefix.reserve(level);
         for ( std::size_t k = 0; k < level; ++k )
         {
            fixed_prefix.push_back(st.ref_levels[k].base_vertex);
         }

         // 2. Explore non-base coset candidates `v != rl.base_vertex` with Sims coset pruning.
         std::vector<std::uint32_t> tried_reps;
         tried_reps.push_back(rl.base_vertex);
         for ( std::size_t ci = 0; ci < candidates.size(); ++ci )
         {
            if ( st.nodes_visited >= MAX_SEARCH_NODES )
            {
               break;
            }
            const std::uint32_t v = candidates[ci];
            if ( v == rl.base_vertex )
            {
               continue;
            }
            const std::vector<Permutation>& sgens = st.known_group.strongGenerators();
            bool already_in_orbit = false;
            for ( std::size_t ti = 0; ti < tried_reps.size(); ++ti )
            {
               if ( inKnownStabilizerOrbit(st.n, sgens, fixed_prefix, tried_reps[ti], v) )
               {
                  already_in_orbit = true;
                  break;
               }
            }
            if ( already_in_orbit )
            {
               continue;
            }
            tried_reps.push_back(v);

            std::vector<std::uint32_t> next_col = individualizeVertex(st.n, col, rl.target_color, v);
            bool trace_ok = true;
            refineColoring(st.n, st.edge_col, next_col, nullptr, &rl.trace, trace_ok);
            if ( trace_ok )
            {
               (void)backtrackAut(st, level + 1u, next_col, false);
            }
         }
         return false;
      }

      // Off the identity spine: return true immediately upon discovering ONE certified coset rep!
      for ( std::size_t ci = 0; ci < candidates.size(); ++ci )
      {
         if ( st.nodes_visited >= MAX_SEARCH_NODES )
         {
            break;
         }
         const std::uint32_t v = candidates[ci];
         std::vector<std::uint32_t> next_col = individualizeVertex(st.n, col, rl.target_color, v);
         bool trace_ok = true;
         refineColoring(st.n, st.edge_col, next_col, nullptr, &rl.trace, trace_ok);
         if ( trace_ok && backtrackAut(st, level + 1u, next_col, false) )
         {
            return true;
         }
      }
      return false;
   }
}

template <typename Integer, typename TagType>
std::vector<Permutation> panda::algorithm::detectSymmetryGenerators(const Matrix<Integer>& input, const TagType tag)
{
   std::vector<Permutation> result;
   const std::size_t m = input.size();
   if ( m <= 2u || m > MAX_AUTO_SYMMETRY_ROWS || input.front().empty() )
   {
      return result;
   }

   const Matrix<BigInteger> big_in = toBigMatrix(input);
   Matrix<BigInteger> norm_u;
   std::vector<std::uint32_t> init_col;
   if ( !prepareNormalizedVectors(big_in, tag, norm_u, init_col) )
   {
      return result;
   }

   ExactBasisInverse eb;
   if ( !computeExactBasisAndInverse(norm_u, eb) )
   {
      return result;
   }

   const std::size_t n = eb.u_proj.size();

   // Pick two distinct 31-bit primes for which Q = U^T U is invertible mod p.
   static const std::int64_t candidate_primes[5] = {
      2147483647LL, 2147483629LL, 2147483587LL, 2147483579LL, 2147483563LL
   };
   std::vector<std::uint32_t> w1;
   std::vector<std::uint32_t> w2;
   int found_primes = 0;
   for ( int pi = 0; pi < 5 && found_primes < 2; ++pi )
   {
      std::vector<std::uint32_t>& target = (found_primes == 0) ? w1 : w2;
      if ( computeModularProjectiveGram(eb.u_proj, candidate_primes[pi], target) )
      {
         ++found_primes;
      }
   }
   if ( found_primes < 2 )
   {
      return result;
   }

   // Compress 64-bit modular pairs (w1, w2) into compact 32-bit edge color IDs.
   std::vector<std::uint64_t> pairs(n * n, 0ULL);
   for ( std::size_t idx = 0; idx < n * n; ++idx )
   {
      pairs[idx] = (static_cast<std::uint64_t>(w1[idx]) << 32u) | static_cast<std::uint64_t>(w2[idx]);
   }
   std::vector<std::uint64_t> sorted_pairs = pairs;
   std::sort(sorted_pairs.begin(), sorted_pairs.end());
   sorted_pairs.erase(std::unique(sorted_pairs.begin(), sorted_pairs.end()), sorted_pairs.end());

   std::vector<std::uint32_t> edge_col(n * n, 0u);
   for ( std::size_t idx = 0; idx < n * n; ++idx )
   {
      const auto it = std::lower_bound(sorted_pairs.begin(), sorted_pairs.end(), pairs[idx]);
      edge_col[idx] = static_cast<std::uint32_t>(it - sorted_pairs.begin());
   }

   // Seed initial vertex colors with (role, diagonal self-invariant).
   std::vector<std::pair<std::uint32_t, std::uint32_t>> v_init(n);
   for ( std::size_t v = 0; v < n; ++v )
   {
      v_init[v] = std::make_pair(init_col[v], edge_col[v * n + v]);
   }
   std::vector<std::pair<std::uint32_t, std::uint32_t>> sorted_v = v_init;
   std::sort(sorted_v.begin(), sorted_v.end());
   sorted_v.erase(std::unique(sorted_v.begin(), sorted_v.end()), sorted_v.end());

   std::vector<std::uint32_t> root_col(n, 0u);
   for ( std::size_t v = 0; v < n; ++v )
   {
      const auto it = std::lower_bound(sorted_v.begin(), sorted_v.end(), v_init[v]);
      root_col[v] = static_cast<std::uint32_t>(it - sorted_v.begin());
   }

   bool dummy_ok = true;
   const std::size_t root_nc = refineColoring(n, edge_col, root_col, nullptr, nullptr, dummy_ok);
   if ( root_nc == n )
   {
      return result; // Trivial automorphism group
   }

   // Build the identity reference path down to a discrete leaf.
   std::vector<RefLevel> ref_levels;
   std::vector<std::uint32_t> cur_col = root_col;
   std::size_t cur_nc = root_nc;
   while ( cur_nc < n )
   {
      RefLevel rl;
      rl.target_color = pickTargetColor(n, cur_nc, cur_col);
      for ( std::size_t v = 0; v < n; ++v )
      {
         if ( cur_col[v] == rl.target_color )
         {
            rl.base_vertex = static_cast<std::uint32_t>(v);
            break;
         }
      }
      cur_col = individualizeVertex(n, cur_col, rl.target_color, rl.base_vertex);
      bool ok = true;
      cur_nc = refineColoring(n, edge_col, cur_col, &rl.trace, nullptr, ok);
      ref_levels.push_back(std::move(rl));
   }
   const std::vector<std::uint32_t> ref_leaf_col = cur_col;

   SearchState st(n, eb, init_col, edge_col, ref_levels, ref_leaf_col);
   (void)backtrackAut(st, 0u, root_col, true);

   // Truncate virtual anchor vertex `n == m + 1` (if appended for tag::vertex) to degree `m`.
   result.reserve(st.found_gens.size());
   for ( std::size_t gi = 0; gi < st.found_gens.size(); ++gi )
   {
      Permutation p = st.found_gens[gi];
      if ( p.size() > m )
      {
         if ( p[m] != static_cast<std::uint32_t>(m) )
         {
            continue;
         }
         p.resize(m);
      }
      if ( !isIdentityPermutation(p) )
      {
         result.push_back(std::move(p));
      }
   }
   return result;
}

template <typename Integer, typename TagType>
PermutationGroup panda::algorithm::detectSymmetryGroup(const Matrix<Integer>& input, const TagType tag)
{
   return PermutationGroup(input.size(), detectSymmetryGenerators(input, tag));
}
