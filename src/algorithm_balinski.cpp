
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "algorithm_balinski.h"

#include <cstdint>
#include <queue>
#include <unordered_set>

using namespace panda::algorithm;

namespace
{
   bool bitsetContainsAll(const FaceBitset& superset, const FaceBitset& subset) noexcept
   {
      const std::size_t n = subset.words.size();
      if ( superset.words.size() < n )
      {
         return false;
      }
      for ( std::size_t w = 0; w < n; ++w )
      {
         if ( (superset.words[w] & subset.words[w]) != subset.words[w] )
         {
            return false;
         }
      }
      return true;
   }

   bool bitsetIsAllZero(const FaceBitset& b) noexcept
   {
      for ( std::size_t w = 0; w < b.words.size(); ++w )
      {
         if ( b.words[w] != 0ULL )
         {
            return false;
         }
      }
      return true;
   }

   void bitsetAndInPlace(FaceBitset& dst, const FaceBitset& src) noexcept
   {
      const std::size_t n = dst.words.size();
      for ( std::size_t w = 0; w < n; ++w )
      {
         dst.words[w] &= (w < src.words.size()) ? src.words[w] : 0ULL;
      }
   }
}

panda::algorithm::BalinskiTracker::BalinskiTracker(const std::size_t rank_r,
                                                   const std::size_t full_degree,
                                                   const FaceBitset& nonzero_generators,
                                                   const PermutationGroup& h_group)
:
   rank_r_(rank_r),
   full_degree_(full_degree),
   nonzero_generators_(nonzero_generators),
   h_group_(&h_group),
   point_orbit_masks_(),
   point_orbit_rep_bits_(),
   lineality_reps_(full_degree),
   cone_is_pointed_(false),
   expanded_valid_orbits_(0u),
   orbit_bitsets_(),
   orbit_star_reps_(),
   popped_()
{
   if ( rank_r_ < 3u || full_degree_ == 0u )
   {
      return;
   }

   if ( h_group_->isTrivial() )
   {
      lineality_reps_ = nonzero_generators_;
      cone_is_pointed_ = bitsetIsAllZero(lineality_reps_);
      return;
   }

   const std::vector<Permutation>& sgens = h_group_->strongGenerators();
   std::vector<bool> visited(full_degree_, false);
   std::queue<std::size_t> q;

   for ( std::size_t v = 0; v < full_degree_; ++v )
   {
      if ( visited[v] || !nonzero_generators_.test(v) )
      {
         continue;
      }
      FaceBitset mask(full_degree_);
      visited[v] = true;
      mask.set(v);
      q.push(v);
      while ( !q.empty() )
      {
         const std::size_t cur = q.front();
         q.pop();
         for ( std::size_t gi = 0; gi < sgens.size(); ++gi )
         {
            const std::size_t nxt = static_cast<std::size_t>(sgens[gi][cur]);
            if ( !visited[nxt] )
            {
               visited[nxt] = true;
               mask.set(nxt);
               q.push(nxt);
            }
         }
      }
      point_orbit_masks_.push_back(std::move(mask));
      point_orbit_rep_bits_.push_back(v);
      lineality_reps_.set(v);
   }
   cone_is_pointed_ = bitsetIsAllZero(lineality_reps_);
}

void panda::algorithm::BalinskiTracker::onOrbitDiscovered(const FaceBitset& b)
{
   if ( rank_r_ < 3u )
   {
      return;
   }
   FaceBitset star_reps(full_degree_);
   if ( h_group_->isTrivial() )
   {
      star_reps = b;
      bitsetAndInPlace(star_reps, nonzero_generators_);
   }
   else
   {
      for ( std::size_t k = 0; k < point_orbit_masks_.size(); ++k )
      {
         if ( bitsetContainsAll(b, point_orbit_masks_[k]) )
         {
            star_reps.set(point_orbit_rep_bits_[k]);
         }
      }
   }

   if ( !cone_is_pointed_ )
   {
      bitsetAndInPlace(lineality_reps_, star_reps);
      if ( bitsetIsAllZero(lineality_reps_) )
      {
         cone_is_pointed_ = true;
      }
   }

   orbit_bitsets_.push_back(b);
   orbit_star_reps_.push_back(std::move(star_reps));
   popped_.push_back(false);
}

void panda::algorithm::BalinskiTracker::onOrbitPopped(const std::size_t orbit_idx)
{
   if ( orbit_idx < popped_.size() )
   {
      popped_[orbit_idx] = true;
      std::vector<std::uint64_t>().swap(orbit_bitsets_[orbit_idx].words);
      std::vector<std::uint64_t>().swap(orbit_star_reps_[orbit_idx].words);
   }
}

void panda::algorithm::BalinskiTracker::onValidOrbitExpanded() noexcept
{
   ++expanded_valid_orbits_;
}

bool panda::algorithm::BalinskiTracker::canTerminate() const
{
   if ( rank_r_ < 3u || !cone_is_pointed_ || expanded_valid_orbits_ == 0u )
   {
      return false;
   }

   const std::size_t num_orbits = popped_.size();
   std::vector<std::size_t> pending;
   for ( std::size_t i = 0; i < num_orbits; ++i )
   {
      if ( !popped_[i] )
      {
         pending.push_back(i);
      }
   }
   if ( pending.empty() )
   {
      return true;
   }

   // Criterion 2 (Common-Generator Star): check if \bigcap_{O \in pending} \bigcap_{B \in O} B
   // contains at least one active non-zero generator.
   FaceBitset common_star = orbit_star_reps_[pending[0]];
   for ( std::size_t pi = 1u; pi < pending.size(); ++pi )
   {
      bitsetAndInPlace(common_star, orbit_star_reps_[pending[pi]]);
   }
   if ( !bitsetIsAllZero(common_star) )
   {
      return true;
   }

   // Criterion 1 (Balinski (r - 1)-Connectivity Vertex-Cut Bound): |U| < r - 1.
   const std::size_t cut_limit = rank_r_ - 1u;
   if ( pending.size() >= cut_limit )
   {
      return false;
   }
   if ( h_group_->isTrivial() )
   {
      return true;
   }

   const std::vector<Permutation>& sgens = h_group_->strongGenerators();
   std::size_t total_unexpanded_facets = 0u;
   for ( std::size_t pi = 0; pi < pending.size(); ++pi )
   {
      const FaceBitset& rep = orbit_bitsets_[pending[pi]];
      std::unordered_set<FaceBitset, FaceBitsetHash> orb_seen;
      std::queue<FaceBitset> q;
      orb_seen.insert(rep);
      q.push(rep);
      ++total_unexpanded_facets;
      if ( total_unexpanded_facets >= cut_limit )
      {
         return false;
      }
      while ( !q.empty() )
      {
         const FaceBitset cur = q.front();
         q.pop();
         for ( std::size_t gi = 0; gi < sgens.size(); ++gi )
         {
            FaceBitset nxt = applyPermutation(sgens[gi], cur);
            if ( orb_seen.insert(nxt).second )
            {
               ++total_unexpanded_facets;
               if ( total_unexpanded_facets >= cut_limit )
               {
                  return false;
               }
               q.push(std::move(nxt));
            }
         }
      }
   }
   return total_unexpanded_facets < cut_limit;
}
