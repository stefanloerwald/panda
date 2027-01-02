
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstdint>

namespace panda
{
   /// returns the number of active bits in an unsigned integer.
   inline int popcount(unsigned int) noexcept;
   inline int popcount(unsigned long) noexcept;
   inline int popcount(unsigned long long) noexcept;
}

#include "popcount.tpp"

