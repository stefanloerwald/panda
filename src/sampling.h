
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

#include <cstddef>

namespace panda
{
   namespace sampling
   {
      /// Returns true if Adjacency Sampling (--sampling) was requested on the command line.
      bool enabled(int argc, char** argv);

      /// Returns the vertex/generator cutoff n_cutoff for Adjacency Sampling
      /// (--sampling-cutoff=<n> or --recursion-min-vertices=<n>).
      /// Defaults to 40 when --sampling is enabled without an explicit cutoff, or 0 otherwise.
      std::size_t cutoff(int argc, char** argv);
   }
}
