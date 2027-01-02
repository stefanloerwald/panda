
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#pragma once

namespace panda
{
   namespace method
   {
      /// Expands reduced symmetry-orbit representatives into their full orbits under Maps
      /// and prints per-class orbit sizes to stderr.
      int expand(int argc, char** argv);
   }
}
