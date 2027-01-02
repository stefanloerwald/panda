
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "sampling.h"

#include <cassert>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>

namespace
{
   std::size_t parsePositiveCutoff(const char* str, const char* option_name)
   {
      std::istringstream ss(str);
      long long val = 0;
      char extra = '\0';
      if ( !(ss >> val) || (ss >> extra) || val <= 0 )
      {
         throw std::invalid_argument(std::string("Option \"") + option_name +
                                     "\" expects a positive integer argument.");
      }
      return static_cast<std::size_t>(val);
   }
}

bool panda::sampling::enabled(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   for ( int i = 1; i < argc; ++i )
   {
      if ( std::strcmp(argv[i], "--sampling") == 0 ||
           std::strncmp(argv[i], "--sampling-cutoff=", 18) == 0 )
      {
         return true;
      }
   }
   return false;
}

std::size_t panda::sampling::cutoff(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   for ( int i = 1; i < argc; ++i )
   {
      if ( std::strncmp(argv[i], "--sampling-cutoff=", 18) == 0 )
      {
         return parsePositiveCutoff(argv[i] + 18, "--sampling-cutoff");
      }
      if ( std::strncmp(argv[i], "--recursion-min-vertices=", 25) == 0 )
      {
         return parsePositiveCutoff(argv[i] + 25, "--recursion-min-vertices");
      }
   }
   return enabled(argc, argv) ? std::size_t{40} : std::size_t{0};
}
