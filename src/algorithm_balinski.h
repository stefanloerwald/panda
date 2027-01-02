
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>
#include <vector>

#include "algorithm_symmetry_group.h"

namespace panda
{
   namespace algorithm
   {
      /// Tracks discovered and expanded facet/vertex orbits of a projected rank-r cone
      /// inside Recursive Adjacency Decomposition and tests exact early-termination
      /// criteria derived from Balinski's Theorem (Bremner, Dutour Sikiric & Schürmann 2009):
      ///
      ///  1. Constructive Pointedness Certificate: certifies C \cap (-C) = {0} purely via
      ///     64-bit incidence bitsets once no non-zero generator lies on all discovered orbits.
      ///  2. Common-Generator Star Criterion: if all remaining unexpanded facets U share at
      ///     least one common non-zero generator v (U \subseteq Star(v)), V(G(C)) \setminus U
      ///     remains connected, so no undiscovered facets exist.
      ///  3. Balinski (r - 1)-Connectivity Cut Criterion: if the total number of individual
      ///     facets across all remaining unexpanded orbits satisfies |U| < r - 1, U cannot
      ///     form a vertex cut in the facet-ridge graph G(C), so enumeration is complete.
      class BalinskiTracker
      {
      public:
         BalinskiTracker(std::size_t rank_r,
                         std::size_t full_degree,
                         const FaceBitset& nonzero_generators,
                         const PermutationGroup& h_group);
         BalinskiTracker(const BalinskiTracker&) = delete;
         BalinskiTracker& operator=(const BalinskiTracker&) = delete;

         /// Register a newly discovered orbit representative with incidence bitset `b`.
         void onOrbitDiscovered(const FaceBitset& b);

         /// Mark orbit `orbit_idx` as popped from the unexpanded priority queue.
         void onOrbitPopped(std::size_t orbit_idx);

         /// Record completion of a valid rank-(r - 1) facet orbit expansion.
         void onValidOrbitExpanded() noexcept;

         /// Returns true once the cone is constructively certified to be pointed.
         bool isConePointed() const noexcept { return cone_is_pointed_; }

         /// Returns true if all remaining unexpanded orbits cannot separate any undiscovered
         /// facet from the already-expanded orbits. Must only be queried when no worker is
         /// currently mid-expansion.
         bool canTerminate() const;

      private:
         std::size_t rank_r_;
         std::size_t full_degree_;
         FaceBitset nonzero_generators_;
         const PermutationGroup* h_group_;
         std::vector<FaceBitset> point_orbit_masks_;
         std::vector<std::size_t> point_orbit_rep_bits_;
         FaceBitset lineality_reps_;
         bool cone_is_pointed_;
         std::size_t expanded_valid_orbits_;
         std::vector<FaceBitset> orbit_bitsets_;
         std::vector<FaceBitset> orbit_star_reps_;
         std::vector<bool> popped_;
      };
   }
}
