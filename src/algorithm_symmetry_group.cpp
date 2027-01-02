
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "algorithm_symmetry_group.h"

#include <algorithm>
#include <cassert>
#include <limits>
#include <memory>
#include <queue>
#include <unordered_map>
#include <unordered_set>

#include "popcount.h"

using namespace panda::algorithm;

namespace
{
   struct PermHash
   {
      std::size_t operator()(const Permutation& p) const noexcept
      {
         std::uint64_t h = 0x9e3779b97f4a7c15ULL;
         for ( std::size_t i = 0; i < p.size(); ++i )
         {
            std::uint64_t x = static_cast<std::uint64_t>(p[i]) + 0x9e3779b97f4a7c15ULL;
            x = (x ^ (x >> 30u)) * 0xbf58476d1ce4e5b9ULL;
            x = (x ^ (x >> 27u)) * 0x94d049bb133111ebULL;
            h ^= (x ^ (x >> 31u)) + 0x9e3779b97f4a7c15ULL + (h << 6u) + (h >> 2u);
         }
         return static_cast<std::size_t>(h);
      }
   };

   inline std::uint64_t fastMix64(std::uint64_t z) noexcept
   {
      z += 0x9e3779b97f4a7c15ULL;
      z = (z ^ (z >> 30u)) * 0xbf58476d1ce4e5b9ULL;
      z = (z ^ (z >> 27u)) * 0x94d049bb133111ebULL;
      return z ^ (z >> 31u);
   }

   /// Compute an exact G-equivariant vertex coloring of {0, ..., m-1} induced by bitset B.
   /// Uses 2 rounds of sort-free additive orbital hashing over the smaller of B or its complement.
   std::vector<std::uint64_t> computeEquivariantColoring(const std::size_t degree,
                                                         const FaceBitset& b,
                                                         const OrbitalColoring* coloring)
   {
      std::vector<std::uint64_t> col(degree, 0ULL);
      std::size_t b_cnt = 0u;
      for ( std::size_t w = 0; w < b.words.size(); ++w )
      {
         b_cnt += static_cast<std::size_t>(__builtin_popcountll(b.words[w]));
      }
      const bool use_complement = (b_cnt > degree / 2u);
      std::vector<std::uint32_t> active;
      active.reserve(use_complement ? (degree - b_cnt) : b_cnt);
      for ( std::size_t v = 0; v < degree; ++v )
      {
         const bool in_b = b.test(v);
         col[v] = in_b ? 1ULL : 0ULL;
         if ( in_b != use_complement )
         {
            active.push_back(static_cast<std::uint32_t>(v));
         }
      }
      if ( coloring == nullptr || coloring->empty() || coloring->degree != degree || active.empty() )
      {
         return col;
      }

      const std::size_t asz = active.size();
      std::vector<std::uint64_t> next_col(degree, 0ULL);
      // Round 1: orbital multiset hash over active points (smaller of B or ~B).
      for ( std::size_t v = 0; v < degree; ++v )
      {
         const std::uint16_t* row = &coloring->color[v * degree];
         std::uint64_t s1 = 0ULL;
         for ( std::size_t ai = 0; ai < asz; ++ai )
         {
            s1 += fastMix64(static_cast<std::uint64_t>(row[active[ai]]) + 1ULL);
         }
         std::uint64_t h = fastMix64(s1 ^ (col[v] * 0x517cc1b727220a95ULL));
         h &= ~(std::uint64_t(1) << 63u);
         if ( col[v] != 0ULL )
         {
            h |= (std::uint64_t(1) << 63u);
         }
         next_col[v] = h;
      }
      col.swap(next_col);

      // Round 2: 1-WL refinement over active points using Round-1 signatures (still sort-free!).
      for ( std::size_t v = 0; v < degree; ++v )
      {
         const std::uint16_t* row = &coloring->color[v * degree];
         std::uint64_t s1 = 0ULL;
         for ( std::size_t ai = 0; ai < asz; ++ai )
         {
            const std::uint32_t u = active[ai];
            s1 += fastMix64(col[u] ^ (static_cast<std::uint64_t>(row[u]) * 0x9e3779b97f4a7c15ULL));
         }
         std::uint64_t h = fastMix64(s1 ^ col[v]);
         h &= ~(std::uint64_t(1) << 63u);
         if ( b.test(v) )
         {
            h |= (std::uint64_t(1) << 63u);
         }
         next_col[v] = h;
      }
      col.swap(next_col);
      return col;
   }

   /// Apply inverse of permutation h to bitset b: returns { v : h[v] in b }.
   FaceBitset applyInversePermutation(const Permutation& h, const FaceBitset& b)
   {
      const std::size_t n = h.size();
      FaceBitset out(n);
      for ( std::size_t v = 0; v < n; ++v )
      {
         if ( b.test(static_cast<std::size_t>(h[v])) )
         {
            out.set(v);
         }
      }
      return out;
   }
}

std::size_t panda::algorithm::FaceBitset::count() const noexcept
{
   std::size_t c = 0;
   for ( std::size_t i = 0; i < words.size(); ++i )
   {
      c += static_cast<std::size_t>(__builtin_popcountll(words[i]));
   }
   return c;
}

std::size_t panda::algorithm::FaceBitsetHash::operator()(const FaceBitset& b) const noexcept
{
   std::uint64_t h = 0x9e3779b97f4a7c15ULL;
   for ( std::size_t i = 0; i < b.words.size(); ++i )
   {
      std::uint64_t x = b.words[i] + 0x9e3779b97f4a7c15ULL;
      x = (x ^ (x >> 30u)) * 0xbf58476d1ce4e5b9ULL;
      x = (x ^ (x >> 27u)) * 0x94d049bb133111ebULL;
      h ^= (x ^ (x >> 31u)) + 0x9e3779b97f4a7c15ULL + (h << 6u) + (h >> 2u);
   }
   return static_cast<std::size_t>(h);
}

Permutation panda::algorithm::identityPermutation(const std::size_t degree)
{
   Permutation p(degree);
   for ( std::size_t i = 0; i < degree; ++i )
   {
      p[i] = static_cast<std::uint32_t>(i);
   }
   return p;
}

Permutation panda::algorithm::composePermutations(const Permutation& a, const Permutation& b)
{
   assert( a.size() == b.size() );
   const std::size_t n = a.size();
   Permutation c(n);
   for ( std::size_t i = 0; i < n; ++i )
   {
      c[i] = a[b[i]];
   }
   return c;
}

Permutation panda::algorithm::invertPermutation(const Permutation& p)
{
   const std::size_t n = p.size();
   Permutation inv(n);
   for ( std::size_t i = 0; i < n; ++i )
   {
      inv[p[i]] = static_cast<std::uint32_t>(i);
   }
   return inv;
}

bool panda::algorithm::isIdentityPermutation(const Permutation& p) noexcept
{
   for ( std::size_t i = 0; i < p.size(); ++i )
   {
      if ( p[i] != static_cast<std::uint32_t>(i) )
      {
         return false;
      }
   }
   return true;
}

FaceBitset panda::algorithm::applyPermutation(const Permutation& p, const FaceBitset& b)
{
   const std::size_t n = p.size();
   FaceBitset out(n);
   for ( std::size_t w = 0; w < b.words.size(); ++w )
   {
      std::uint64_t bits = b.words[w];
      while ( bits != 0ULL )
      {
         const std::size_t tz = static_cast<std::size_t>(__builtin_ctzll(bits));
         bits &= (bits - 1ULL);
         const std::size_t idx = (w << 6u) | tz;
         if ( idx < n )
         {
            out.set(static_cast<std::size_t>(p[idx]));
         }
      }
   }
   return out;
}

panda::algorithm::PermutationGroup::PermutationGroup()
:
   degree_(0),
   base_(),
   levels_(),
   strong_gens_(),
   order_(1),
   order_overflow_(false),
   small_elements_()
{
}

panda::algorithm::PermutationGroup::PermutationGroup(const std::size_t deg, const std::vector<Permutation>& generators)
:
   degree_(deg),
   base_(),
   levels_(),
   strong_gens_(),
   order_(1),
   order_overflow_(false),
   small_elements_()
{
   for ( std::size_t i = 0; i < generators.size(); ++i )
   {
      assert( generators[i].size() == degree_ );
      if ( !isIdentityPermutation(generators[i]) )
      {
         insertGenerator(generators[i]);
      }
   }

   // Standard deterministic Schreier-Sims completion from bottom level upward.
   bool changed = true;
   while ( changed )
   {
      changed = false;
      for ( std::size_t lvl_rev = levels_.size(); lvl_rev > 0; --lvl_rev )
      {
         const std::size_t lvl = lvl_rev - 1u;
         for ( std::size_t oi = 0; oi < levels_[lvl].orbit.size(); ++oi )
         {
            const std::uint32_t pt = levels_[lvl].orbit[oi];
            const Permutation u = transversalElement(lvl, pt);
            for ( std::size_t gi = 0; gi < levels_[lvl].gens.size(); ++gi )
            {
               const Permutation& s = levels_[lvl].gens[gi];
               const std::uint32_t img = s[pt];
               const Permutation u_img = transversalElement(lvl, img);
               const Permutation w = composePermutations(invertPermutation(u_img), composePermutations(s, u));
               if ( isIdentityPermutation(w) )
               {
                  continue;
               }
               std::size_t fail_lvl = 0;
               Permutation res;
               if ( !sift(w, fail_lvl, res) )
               {
                  insertGenerator(res);
                  changed = true;
                  break;
               }
            }
            if ( changed )
            {
               break;
            }
         }
         if ( changed )
         {
            break;
         }
      }
   }

   finalizeOrderAndCache();
}

Permutation panda::algorithm::PermutationGroup::transversalElement(const std::size_t level_idx, const std::uint32_t pt) const
{
   const Level& lv = levels_[level_idx];
   const int pos = lv.pos_in_orbit[pt];
   assert( pos >= 0 );
   if ( !lv.transversal.empty() )
   {
      return lv.transversal[static_cast<std::size_t>(pos)];
   }
   // Reconstruct from Schreier tree
   std::vector<int> chain;
   std::uint32_t cur = pt;
   while ( cur != lv.beta )
   {
      chain.push_back(lv.parent_gen[cur]);
      cur = static_cast<std::uint32_t>(lv.parent[cur]);
   }
   Permutation u = identityPermutation(degree_);
   for ( std::size_t i = chain.size(); i > 0; --i )
   {
      u = composePermutations(lv.gens[static_cast<std::size_t>(chain[i - 1u])], u);
   }
   return u;
}

void panda::algorithm::PermutationGroup::rebuildOrbit(const std::size_t level_idx)
{
   Level& lv = levels_[level_idx];
   lv.orbit.clear();
   lv.pos_in_orbit.assign(degree_, -1);
   lv.parent.assign(degree_, -1);
   lv.parent_gen.assign(degree_, -1);
   lv.transversal.clear();

   lv.orbit.push_back(lv.beta);
   lv.pos_in_orbit[lv.beta] = 0;
   const bool materialize = (degree_ <= 1024u);
   if ( materialize )
   {
      lv.transversal.push_back(identityPermutation(degree_));
   }

   for ( std::size_t head = 0; head < lv.orbit.size(); ++head )
   {
      const std::uint32_t u = lv.orbit[head];
      for ( std::size_t gi = 0; gi < lv.gens.size(); ++gi )
      {
         const std::uint32_t v = lv.gens[gi][u];
         if ( lv.pos_in_orbit[v] == -1 )
         {
            lv.pos_in_orbit[v] = static_cast<int>(lv.orbit.size());
            lv.orbit.push_back(v);
            lv.parent[v] = static_cast<int>(u);
            lv.parent_gen[v] = static_cast<int>(gi);
            if ( materialize )
            {
               lv.transversal.push_back(composePermutations(lv.gens[gi], lv.transversal[head]));
            }
         }
      }
   }
}

bool panda::algorithm::PermutationGroup::sift(const Permutation& g, std::size_t& fail_level, Permutation& residue) const
{
   residue = g;
   for ( std::size_t i = 0; i < levels_.size(); ++i )
   {
      const std::uint32_t img = residue[levels_[i].beta];
      if ( levels_[i].pos_in_orbit[img] < 0 )
      {
         fail_level = i;
         return false;
      }
      if ( img != levels_[i].beta )
      {
         const Permutation u = transversalElement(i, img);
         residue = composePermutations(invertPermutation(u), residue);
      }
   }
   fail_level = levels_.size();
   return isIdentityPermutation(residue);
}

void panda::algorithm::PermutationGroup::insertGenerator(const Permutation& g)
{
   std::size_t fail_lvl = 0;
   Permutation res;
   if ( sift(g, fail_lvl, res) )
   {
      return;
   }
   if ( fail_lvl == levels_.size() )
   {
      std::uint32_t moved = 0u;
      for ( std::size_t pt = 0; pt < degree_; ++pt )
      {
         if ( res[pt] != static_cast<std::uint32_t>(pt) )
         {
            moved = static_cast<std::uint32_t>(pt);
            break;
         }
      }
      base_.push_back(moved);
      Level lv;
      lv.beta = moved;
      levels_.push_back(lv);
   }
   for ( std::size_t i = 0; i <= fail_lvl; ++i )
   {
      levels_[i].gens.push_back(res);
      rebuildOrbit(i);
   }
}

void panda::algorithm::PermutationGroup::finalizeOrderAndCache()
{
   order_ = 1ULL;
   order_overflow_ = false;
   for ( std::size_t i = 0; i < levels_.size(); ++i )
   {
      const std::uint64_t osz = static_cast<std::uint64_t>(levels_[i].orbit.size());
      if ( !order_overflow_ && osz > 0ULL && order_ > std::numeric_limits<std::uint64_t>::max() / osz )
      {
         order_overflow_ = true;
         order_ = std::numeric_limits<std::uint64_t>::max();
      }
      else if ( !order_overflow_ )
      {
         order_ *= osz;
      }
   }

   strong_gens_.clear();
   std::unordered_set<Permutation, PermHash> seen_g;
   for ( std::size_t i = 0; i < levels_.size(); ++i )
   {
      for ( std::size_t j = 0; j < levels_[i].gens.size(); ++j )
      {
         if ( seen_g.insert(levels_[i].gens[j]).second )
         {
            strong_gens_.push_back(levels_[i].gens[j]);
         }
      }
   }

   small_elements_.clear();
   if ( !order_overflow_ && order_ > 1ULL && order_ <= 512ULL )
   {
      small_elements_ = elements();
   }
}

bool panda::algorithm::PermutationGroup::contains(const Permutation& p) const
{
   assert( p.size() == degree_ );
   std::size_t fail_lvl = 0;
   Permutation res;
   return sift(p, fail_lvl, res);
}

std::vector<Permutation> panda::algorithm::PermutationGroup::elements() const
{
   std::vector<Permutation> out;
   out.push_back(identityPermutation(degree_));
   for ( std::size_t i = 0; i < levels_.size(); ++i )
   {
      std::vector<Permutation> next;
      next.reserve(out.size() * levels_[i].orbit.size());
      for ( std::size_t j = 0; j < out.size(); ++j )
      {
         for ( std::size_t oi = 0; oi < levels_[i].orbit.size(); ++oi )
         {
            const Permutation u = transversalElement(i, levels_[i].orbit[oi]);
            next.push_back(composePermutations(out[j], u));
         }
      }
      out.swap(next);
   }
   return out;
}

OrbitalColoring panda::algorithm::PermutationGroup::buildOrbitalColoring() const
{
   OrbitalColoring oc;
   if ( isTrivial() || degree_ == 0u || degree_ > 1024u )
   {
      return oc;
   }
   oc.degree = degree_;
   oc.color.assign(degree_ * degree_, 0u);

   // Partition {0, ..., degree - 1} into G-orbits using strong_gens_.
   std::vector<int> orb_id(degree_, -1);
   std::vector<std::uint32_t> orb_rep;
   std::vector<Permutation> to_pt(degree_);
   for ( std::size_t start = 0; start < degree_; ++start )
   {
      if ( orb_id[start] != -1 )
      {
         continue;
      }
      const int cid = static_cast<int>(orb_rep.size());
      orb_rep.push_back(static_cast<std::uint32_t>(start));
      orb_id[start] = cid;
      to_pt[start] = identityPermutation(degree_);
      std::queue<std::uint32_t> q;
      q.push(static_cast<std::uint32_t>(start));
      while ( !q.empty() )
      {
         const std::uint32_t u = q.front();
         q.pop();
         for ( std::size_t gi = 0; gi < strong_gens_.size(); ++gi )
         {
            const std::uint32_t v = strong_gens_[gi][u];
            if ( orb_id[v] == -1 )
            {
               orb_id[v] = cid;
               to_pt[v] = composePermutations(strong_gens_[gi], to_pt[u]);
               q.push(v);
            }
         }
      }
   }

   // For each G-orbit representative r_c, compute point stabilizer G_{r_c} via Schreier generators
   // of the orbit of r_c, and partition {0, ..., degree - 1} into G_{r_c}-orbits.
   std::uint16_t next_color = 0u;
   std::vector<std::vector<std::uint16_t>> rep_colors(orb_rep.size(), std::vector<std::uint16_t>(degree_, 0u));
   for ( std::size_t c = 0; c < orb_rep.size(); ++c )
   {
      // Collect vertices in the G-orbit of orb_rep[c]
      std::vector<std::uint32_t> r_orb;
      for ( std::size_t v = 0; v < degree_; ++v )
      {
         if ( orb_id[v] == static_cast<int>(c) )
         {
            r_orb.push_back(static_cast<std::uint32_t>(v));
         }
      }
      // Build Schreier generators of the point stabilizer G_r
      std::vector<Permutation> stab_r_gens;
      std::unordered_set<Permutation, PermHash> seen_s;
      for ( std::size_t i = 0; i < r_orb.size(); ++i )
      {
         const std::uint32_t u = r_orb[i];
         for ( std::size_t gi = 0; gi < strong_gens_.size(); ++gi )
         {
            const std::uint32_t v = strong_gens_[gi][u];
            const Permutation w = composePermutations(invertPermutation(to_pt[v]),
                                                      composePermutations(strong_gens_[gi], to_pt[u]));
            if ( !isIdentityPermutation(w) && seen_s.insert(w).second )
            {
               stab_r_gens.push_back(w);
            }
         }
      }
      // Orbits of G_r on {0, ..., degree - 1}
      std::vector<int> sub_id(degree_, -1);
      for ( std::size_t v = 0; v < degree_; ++v )
      {
         if ( sub_id[v] != -1 )
         {
            continue;
         }
         const std::uint16_t col_val = next_color;
         if ( next_color < std::numeric_limits<std::uint16_t>::max() )
         {
            ++next_color;
         }
         sub_id[v] = static_cast<int>(col_val);
         rep_colors[c][v] = col_val;
         std::queue<std::uint32_t> q;
         q.push(static_cast<std::uint32_t>(v));
         while ( !q.empty() )
         {
            const std::uint32_t cur = q.front();
            q.pop();
            for ( std::size_t si = 0; si < stab_r_gens.size(); ++si )
            {
               const std::uint32_t nxt = stab_r_gens[si][cur];
               if ( sub_id[nxt] == -1 )
               {
                  sub_id[nxt] = static_cast<int>(col_val);
                  rep_colors[c][nxt] = col_val;
                  q.push(nxt);
               }
            }
         }
      }
   }

   for ( std::size_t u = 0; u < degree_; ++u )
   {
      const std::size_t c = static_cast<std::size_t>(orb_id[u]);
      const Permutation inv_tu = invertPermutation(to_pt[u]);
      std::uint16_t* row = &oc.color[u * degree_];
      for ( std::size_t v = 0; v < degree_; ++v )
      {
         row[v] = rep_colors[c][inv_tu[v]];
      }
   }
   return oc;
}

PermutationGroup::CanonicalResult panda::algorithm::PermutationGroup::canonicalize(
   const FaceBitset& b,
   const bool compute_stabilizer,
   const OrbitalColoring* coloring) const
{
   CanonicalResult result;
   if ( isTrivial() )
   {
      result.canonical = b;
      result.to_canonical = identityPermutation(degree_);
      return result;
   }

   const std::size_t n = degree_;

   // Fast path for tiny groups (order <= 512): direct allocation-free scan over cached elements
   // without needing equivariant orbital coloring.
   if ( !small_elements_.empty() )
   {
      std::vector<std::uint32_t> bits_set;
      bits_set.reserve(n);
      for ( std::size_t w = 0; w < b.words.size(); ++w )
      {
         std::uint64_t bits = b.words[w];
         while ( bits != 0ULL )
         {
            const std::size_t tz = static_cast<std::size_t>(__builtin_ctzll(bits));
            bits &= (bits - 1ULL);
            const std::size_t idx = (w << 6u) | tz;
            if ( idx < n )
            {
               bits_set.push_back(static_cast<std::uint32_t>(idx));
            }
         }
      }

      const std::size_t bsz = bits_set.size();
      const std::size_t nw = b.words.size();
      FaceBitset cur_img(n);
      FaceBitset best_img(n);
      std::size_t best_idx = 0u;
      bool have_best = false;
      std::vector<std::size_t> tie_indices;

      for ( std::size_t ei = 0; ei < small_elements_.size(); ++ei )
      {
         const Permutation& g = small_elements_[ei];
         for ( std::size_t w = 0; w < nw; ++w )
         {
            cur_img.words[w] = 0ULL;
         }
         for ( std::size_t bi = 0; bi < bsz; ++bi )
         {
            const std::uint32_t target = g[bits_set[bi]];
            cur_img.words[target >> 6u] |= (std::uint64_t(1) << (target & 63u));
         }
         if ( !have_best || best_img < cur_img )
         {
            have_best = true;
            best_img = cur_img;
            best_idx = ei;
            if ( compute_stabilizer )
            {
               tie_indices.clear();
               tie_indices.push_back(ei);
            }
         }
         else if ( compute_stabilizer && cur_img == best_img )
         {
            tie_indices.push_back(ei);
         }
      }

      result.canonical = best_img;
      result.to_canonical = small_elements_[best_idx];
      if ( compute_stabilizer && tie_indices.size() > 1u )
      {
         const Permutation g0_inv = invertPermutation(small_elements_[best_idx]);
         std::vector<Permutation> raw_gens;
         raw_gens.reserve(tie_indices.size());
         for ( std::size_t i = 1u; i < tie_indices.size(); ++i )
         {
            const Permutation a = composePermutations(g0_inv, small_elements_[tie_indices[i]]);
            if ( !isIdentityPermutation(a) )
            {
               raw_gens.push_back(a);
            }
         }
         if ( !raw_gens.empty() )
         {
            PermutationGroup stab_grp(n, raw_gens);
            result.stab_gens = stab_grp.strongGenerators();
         }
      }
      return result;
   }

   const std::vector<std::uint64_t> col = computeEquivariantColoring(n, b, coloring);

   // General BSGS backtrack with exact 1-WL color-tuple pruning and McKay jump-back orbit pruning.
   const std::size_t L = levels_.size();
   std::vector<std::uint64_t> best_col(L, 0ULL);
   std::vector<std::uint32_t> best_imgs(L, 0u);
   FaceBitset best_img;
   Permutation best_h;
   bool have_best = false;

   // Discovered automorphisms of B (valid permanently even if best_img later improves).
   std::vector<Permutation> stab_gens_B;
   std::vector<std::uint64_t> cur_col(L, 0ULL);
   std::vector<std::uint32_t> prefix_imgs(L, 0u);
   std::vector<Permutation> h_stack(L + 1u, identityPermutation(n));
   std::size_t jump_target = L;

   struct Backtrack
   {
      const PermutationGroup& self;
      const FaceBitset& b;
      const std::vector<std::uint64_t>& col;
      const std::size_t L;
      const std::size_t n;
      std::vector<std::uint64_t>& best_col;
      std::vector<std::uint32_t>& best_imgs;
      FaceBitset& best_img;
      Permutation& best_h;
      bool& have_best;
      std::vector<Permutation>& stab_gens_B;
      std::vector<std::uint64_t>& cur_col;
      std::vector<std::uint32_t>& prefix_imgs;
      std::vector<Permutation>& h_stack;
      std::size_t& jump_target;

      int comparePrefix(const std::size_t len) const
      {
         for ( std::size_t k = 0; k < len; ++k )
         {
            if ( cur_col[k] != best_col[k] )
            {
               return (cur_col[k] > best_col[k]) ? 1 : -1;
            }
         }
         return 0;
      }

      void dfs(const std::size_t lvl)
      {
         const Permutation& h_cur = h_stack[lvl];
         if ( lvl == L )
         {
            const int cmp_c = have_best ? comparePrefix(L) : 1;
            if ( cmp_c < 0 )
            {
               return;
            }
            const FaceBitset img = applyInversePermutation(h_cur, b);
            if ( !have_best || cmp_c > 0 || best_img < img )
            {
               have_best = true;
               best_col = cur_col;
               best_imgs = prefix_imgs;
               best_img = img;
               best_h = h_cur;
            }
            else if ( img == best_img )
            {
               const Permutation a = composePermutations(h_cur, invertPermutation(best_h));
               if ( !isIdentityPermutation(a) )
               {
                  stab_gens_B.push_back(a);
                  std::size_t lca = L;
                  for ( std::size_t k = 0; k < L; ++k )
                  {
                     if ( prefix_imgs[k] != best_imgs[k] )
                     {
                        lca = k;
                        break;
                     }
                  }
                  if ( lca < jump_target )
                  {
                     jump_target = lca;
                  }
               }
            }
            return;
         }

         const Level& lv = self.levels_[lvl];
         const std::size_t osz = lv.orbit.size();

         // Find maximum achievable color at this level under the current prefix.
         std::uint64_t max_c = 0ULL;
         for ( std::size_t oi = 0; oi < osz; ++oi )
         {
            const std::uint64_t c = col[h_cur[lv.orbit[oi]]];
            if ( oi == 0u || c > max_c )
            {
               max_c = c;
            }
         }
         cur_col[lvl] = max_c;
         if ( have_best && comparePrefix(lvl + 1u) < 0 )
         {
            return;
         }

         // Collect candidate orbit positions achieving max_c.
         std::vector<std::size_t> cands;
         for ( std::size_t oi = 0; oi < osz; ++oi )
         {
            if ( col[h_cur[lv.orbit[oi]]] == max_c )
            {
               cands.push_back(oi);
            }
         }

         std::vector<bool> pruned;
         if ( cands.size() > 1u )
         {
            pruned.assign(n, false);
         }

         Permutation& h_next = h_stack[lvl + 1u];
         for ( std::size_t ci = 0; ci < cands.size(); ++ci )
         {
            if ( have_best && comparePrefix(lvl + 1u) < 0 )
            {
               return;
            }
            const std::uint32_t orb_pt = lv.orbit[cands[ci]];
            const std::uint32_t img_pt = h_cur[orb_pt];
            if ( !pruned.empty() && pruned[img_pt] )
            {
               continue;
            }

            prefix_imgs[lvl] = img_pt;
            if ( !lv.transversal.empty() )
            {
               const Permutation& u = lv.transversal[cands[ci]];
               for ( std::size_t j = 0; j < n; ++j )
               {
                  h_next[j] = h_cur[u[j]];
               }
            }
            else
            {
               const Permutation u = self.transversalElement(lvl, orb_pt);
               for ( std::size_t j = 0; j < n; ++j )
               {
                  h_next[j] = h_cur[u[j]];
               }
            }

            dfs(lvl + 1u);

            if ( jump_target < lvl )
            {
               return;
            }
            if ( jump_target == lvl )
            {
               jump_target = L;
            }

            // Orbit pruning: mark all points in the orbit of img_pt under known automorphisms
            // of B that fix prefix_imgs[0 .. lvl - 1].
            if ( !pruned.empty() && !stab_gens_B.empty() && ci + 1u < cands.size() )
            {
               std::vector<const Permutation*> fix_gens;
               for ( std::size_t gi = 0; gi < stab_gens_B.size(); ++gi )
               {
                  bool fixes = true;
                  for ( std::size_t k = 0; k < lvl; ++k )
                  {
                     if ( stab_gens_B[gi][prefix_imgs[k]] != prefix_imgs[k] )
                     {
                        fixes = false;
                        break;
                     }
                  }
                  if ( fixes )
                  {
                     fix_gens.push_back(&stab_gens_B[gi]);
                  }
               }
               if ( !fix_gens.empty() )
               {
                  std::queue<std::uint32_t> q;
                  pruned[img_pt] = true;
                  q.push(img_pt);
                  while ( !q.empty() )
                  {
                     const std::uint32_t cur = q.front();
                     q.pop();
                     for ( std::size_t fi = 0; fi < fix_gens.size(); ++fi )
                     {
                        const std::uint32_t nxt = (*fix_gens[fi])[cur];
                        if ( !pruned[nxt] )
                        {
                           pruned[nxt] = true;
                           q.push(nxt);
                        }
                     }
                  }
               }
            }
         }
      }
   };

   Backtrack bt{*this, b, col, L, n, best_col, best_imgs, best_img, best_h, have_best,
                stab_gens_B, cur_col, prefix_imgs, h_stack, jump_target};
   bt.dfs(0u);

   result.canonical = best_img;
   result.to_canonical = invertPermutation(best_h);
   if ( compute_stabilizer && !stab_gens_B.empty() )
   {
      PermutationGroup stab_grp(n, stab_gens_B);
      result.stab_gens = stab_grp.strongGenerators();
   }
   return result;
}

std::vector<Permutation> panda::algorithm::PermutationGroup::rightCosetReps(
   const PermutationGroup& subgroup,
   const std::size_t max_cosets) const
{
   assert( subgroup.degree() == degree_ );
   std::vector<Permutation> reps;
   if ( isTrivial() )
   {
      reps.push_back(identityPermutation(degree_));
      return reps;
   }
   if ( !order_overflow_ && !subgroup.orderOverflowed() )
   {
      if ( order_ == subgroup.order() )
      {
         reps.push_back(identityPermutation(degree_));
         return reps;
      }
      if ( subgroup.order() > 0ULL && (order_ / subgroup.order()) > static_cast<std::uint64_t>(max_cosets) )
      {
         return reps; // exceeds cap
      }
   }

   // BFS over right cosets U * c using generators of *this.
   // Two elements x, y are in the same right coset U * x == U * y iff x * y^{-1} in U.
   const Permutation id = identityPermutation(degree_);
   reps.push_back(id);
   std::vector<Permutation> reps_inv;
   reps_inv.push_back(id);

   for ( std::size_t head = 0; head < reps.size(); ++head )
   {
      for ( std::size_t gi = 0; gi < strong_gens_.size(); ++gi )
      {
         const Permutation cand = composePermutations(reps[head], strong_gens_[gi]);
         bool found = false;
         for ( std::size_t ri = 0; ri < reps.size(); ++ri )
         {
            const Permutation diff = composePermutations(cand, reps_inv[ri]);
            if ( subgroup.contains(diff) )
            {
               found = true;
               break;
            }
         }
         if ( !found )
         {
            if ( reps.size() >= max_cosets )
            {
               return std::vector<Permutation>();
            }
            reps.push_back(cand);
            reps_inv.push_back(invertPermutation(cand));
         }
      }
   }
   return reps;
}
