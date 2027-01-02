
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace panda
{
   namespace algorithm
   {
      /// Compact dynamic bitset for representing face incidences on m generators.
      struct FaceBitset
      {
         std::vector<std::uint64_t> words;

         FaceBitset() : words() {}
         explicit FaceBitset(std::size_t num_bits)
         :
            words((num_bits + 63u) >> 6u, 0ULL)
         {
         }

         void set(std::size_t idx) noexcept
         {
            words[idx >> 6u] |= (std::uint64_t(1) << (idx & 63u));
         }

         void clear(std::size_t idx) noexcept
         {
            words[idx >> 6u] &= ~(std::uint64_t(1) << (idx & 63u));
         }

         bool test(std::size_t idx) const noexcept
         {
            return ((words[idx >> 6u] >> (idx & 63u)) & 1ULL) != 0ULL;
         }

         std::size_t count() const noexcept;

         bool operator==(const FaceBitset& other) const noexcept
         {
            return words == other.words;
         }

         bool operator!=(const FaceBitset& other) const noexcept
         {
            return words != other.words;
         }

         bool operator<(const FaceBitset& other) const noexcept
         {
            return words < other.words;
         }
      };

      struct FaceBitsetHash
      {
         std::size_t operator()(const FaceBitset& b) const noexcept;
      };

      /// Permutation on {0, ..., degree - 1}.
      using Permutation = std::vector<std::uint32_t>;

      Permutation identityPermutation(std::size_t degree);
      Permutation composePermutations(const Permutation& a, const Permutation& b);
      Permutation invertPermutation(const Permutation& p);
      bool isIdentityPermutation(const Permutation& p) noexcept;
      FaceBitset applyPermutation(const Permutation& p, const FaceBitset& b);

      /// Shared G-invariant 2-point orbital coloring for fast exact Weisfeiler-Lehman refinement.
      struct OrbitalColoring
      {
         std::size_t degree;
         std::vector<std::uint16_t> color; // degree * degree, empty if disabled

         OrbitalColoring() : degree(0), color() {}

         bool empty() const noexcept
         {
            return color.empty();
         }
      };

      /// Base and Strong Generating Set (Schreier-Sims) for a finite permutation group H <= S_m.
      class PermutationGroup
      {
      public:
         struct CanonicalResult
         {
            FaceBitset canonical;
            Permutation to_canonical;            // g0 such that g0(B) = canonical
            std::vector<Permutation> stab_gens;  // generators of Stab_H(B) (only if requested)

            CanonicalResult() : canonical(), to_canonical(), stab_gens() {}
         };

         PermutationGroup();
         PermutationGroup(std::size_t degree, const std::vector<Permutation>& generators);

         std::size_t degree() const noexcept { return degree_; }
         bool isTrivial() const noexcept { return base_.empty(); }
         /// Exact group order capped at UINT64_MAX on overflow (check exact_order_overflow()).
         std::uint64_t order() const noexcept { return order_; }
         bool orderOverflowed() const noexcept { return order_overflow_; }

         const std::vector<std::uint32_t>& base() const noexcept { return base_; }
         const std::vector<Permutation>& strongGenerators() const noexcept { return strong_gens_; }

         bool contains(const Permutation& p) const;
         /// Enumerate all elements of the group (only call when order() is small).
         std::vector<Permutation> elements() const;

         /// Build a G-invariant orbital coloring table for this group (for degree <= 1024).
         OrbitalColoring buildOrbitalColoring() const;

         /// Compute the exact canonical image of bitset B under this group, and optionally
         /// a generating set for the setwise stabilizer Stab_H(B).
         /// If `coloring` is non-empty, it must be invariant under this group (e.g. from a supergroup G >= H).
         CanonicalResult canonicalize(const FaceBitset& b,
                                      bool compute_stabilizer,
                                      const OrbitalColoring* coloring = nullptr) const;

         /// Compute right coset representatives c of subgroup U <= *this (so *this = U * c_1 u ... u U * c_k).
         /// Returns empty vector if the index exceeds `max_cosets`.
         std::vector<Permutation> rightCosetReps(const PermutationGroup& subgroup,
                                                 std::size_t max_cosets) const;

      private:
         struct Level
         {
            std::uint32_t beta;
            std::vector<std::uint32_t> orbit;
            std::vector<int> pos_in_orbit;
            std::vector<Permutation> gens;
            // Compact Schreier tree: parent[pt] and gen_idx[pt] such that gens[gen_idx[pt]](parent[pt]) == pt
            std::vector<int> parent;
            std::vector<int> parent_gen;
            // Materialized transversal[pos](beta) == orbit[pos] when degree <= 1024
            std::vector<Permutation> transversal;

            Level() : beta(0), orbit(), pos_in_orbit(), gens(), parent(), parent_gen(), transversal() {}
         };

         std::size_t degree_;
         std::vector<std::uint32_t> base_;
         std::vector<Level> levels_;
         std::vector<Permutation> strong_gens_;
         std::uint64_t order_;
         bool order_overflow_;
         // Cached explicit elements for tiny groups (order <= 512)
         std::vector<Permutation> small_elements_;

         Permutation transversalElement(std::size_t level_idx, std::uint32_t pt) const;
         void rebuildOrbit(std::size_t level_idx);
         void insertGenerator(const Permutation& g);
         bool sift(const Permutation& g, std::size_t& fail_level, Permutation& residue) const;
         void finalizeOrderAndCache();
      };
   }
}
