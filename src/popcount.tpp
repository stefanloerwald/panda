
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

/// The fastest popcount is done with a hardware instruction.
/// Unfortunately this is not guaranteed to be available on every machine.
/// GCC and CLANG provide a builtin popcount which either performs the hardware
/// instruction or an efficient implementation if the instruction doesn't exist.
/// For any other compiler, we fall back to an efficient implementation,
/// see http://graphics.stanford.edu/~seander/bithacks.html#CountBitsSetParallel

namespace panda
{
   #if defined(__GNUC__) || defined(__clang__)
      int popcount(unsigned int n) noexcept
      {
         return __builtin_popcount(n);
      }
      int popcount(unsigned long n) noexcept
      {
         return __builtin_popcountl(n);
      }
      int popcount(unsigned long long n) noexcept
      {
         return __builtin_popcountll(n);
      }
   #else
      int popcount(unsigned int n) noexcept
      {
         uint32_t v = static_cast<uint32_t>(n);
         v = v - ((v >> 1) & 0x55555555u);
         v = (v & 0x33333333u) + ((v >> 2) & 0x33333333u);
         return static_cast<int>((((v + (v >> 4)) & 0x0F0F0F0Fu) * 0x01010101u) >> 24);
      }
      int popcount(unsigned long long n) noexcept
      {
         uint64_t v = static_cast<uint64_t>(n);
         v = v - ((v >> 1) & 0x5555555555555555ULL);
         v = (v & 0x3333333333333333ULL) + ((v >> 2) & 0x3333333333333333ULL);
         return static_cast<int>((((v + (v >> 4)) & 0x0F0F0F0F0F0F0F0FULL) * 0x0101010101010101ULL) >> 56);
      }
      int popcount(unsigned long n) noexcept
      {
         return popcount(static_cast<unsigned long long>(n));
      }
   #endif
}

