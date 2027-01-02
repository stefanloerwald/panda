
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "method_expand.h"

#include <cassert>
#include <exception>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

#include "algorithm_classes.h"
#include "algorithm_map_operations.h"
#include "algorithm_matrix_operations.h"
#include "algorithm_row_operations.h"
#include "application_name.h"
#include "cast.h"
#include "input_common.h"
#include "input_constraint.h"
#include "input_detection.h"
#include "input_dimension.h"
#include "input_keywords.h"
#include "input_map.h"
#include "input_names.h"
#include "input_vertex.h"
#include "integer_type_selection.h"

using namespace panda;

namespace
{
   template <typename Integer>
   struct ExpandImplementation
   {
      static int call(int argc, char** argv);
   };
}

int panda::method::expand(int argc, char** argv)
{
   assert( argc > 0 && argv != nullptr );
   std::cerr << project::application_acronym << " -- symmetry orbit expansion\n";
   return IntegerTypeSelector<ExpandImplementation>::select(argc, argv);
}

namespace
{
   template <typename Integer>
   Matrix<Integer> toMatrix(const Matrix<int>& m)
   {
      return cast<Integer>(m);
   }

   template <>
   Matrix<int> toMatrix<int>(const Matrix<int>& m)
   {
      return m;
   }

   template <typename Integer>
   int ExpandImplementation<Integer>::call(int argc, char** argv)
   try
   {
      const auto filename = getFilename(argc, argv);
      std::ifstream file(filename.c_str());
      if ( !file )
      {
         throw std::invalid_argument("Failed to open file \"" + filename + "\".");
      }

      Names names;
      Maps maps;
      Equations<int> equations_int;
      Inequalities<int> ineqs_int;
      Vertices<int> conv_int;
      Vertices<int> cone_int;
      Vertices<int> homog_int;
      bool has_ineqs = false;
      bool has_verts = false;

      for ( std::string token; file && input::advanceToNextKeyword(file, token); )
      {
         using namespace input::implementation;
         if ( isKeywordDimension(token) )
         {
            (void)dimension(file);
         }
         else if ( isKeywordNames(token) )
         {
            names = input::implementation::names(file);
         }
         else if ( isKeywordMaps(token) )
         {
            maps = input::implementation::maps(file, names);
         }
         else if ( isKeywordEquations(token) )
         {
            equations_int = constraints<ConstraintType::Equation>(file, names);
         }
         else if ( isKeywordInequalities(token) || isKeywordReducedInequalities(token) )
         {
            const auto part = constraints<ConstraintType::Inequality>(file, names);
            ineqs_int.insert(ineqs_int.end(), part.cbegin(), part.cend());
            has_ineqs = true;
         }
         else if ( isKeywordConvexHull(token) || isKeywordReducedConvexHull(token) )
         {
            const auto part = verticesConvex(file);
            conv_int.insert(conv_int.end(), part.cbegin(), part.cend());
            has_verts = true;
         }
         else if ( isKeywordConicalHull(token) || isKeywordReducedConicalHull(token) )
         {
            const auto part = verticesConical(file);
            cone_int.insert(cone_int.end(), part.cbegin(), part.cend());
            has_verts = true;
         }
         else if ( isKeywordVerticesAndRays(token) )
         {
            const auto part = verticesHomogeneous(file);
            homog_int.insert(homog_int.end(), part.cbegin(), part.cend());
            has_verts = true;
         }
         else
         {
            std::getline(file, token);
         }
      }

      if ( maps.empty() )
      {
         throw std::invalid_argument("Option \"--expand\" requires a \"Maps\" section in the input file.");
      }
      if ( has_ineqs && has_verts )
      {
         throw std::invalid_argument("Input file cannot mix inequalities and vertices for \"--expand\".");
      }
      if ( !has_ineqs && !has_verts )
      {
         throw std::invalid_argument("Input file contains no inequalities or vertices to expand.");
      }

      if ( has_ineqs )
      {
         const auto equations = toMatrix<Integer>(equations_int);
         const auto ineqs = toMatrix<Integer>(ineqs_int);
         const auto norm_maps = equations.empty() ? maps : algorithm::normalize(maps, equations);
         if ( !equations.empty() )
         {
            std::cout << "Equations:\n";
            algorithm::prettyPrint(std::cout, equations, names, "=");
            std::cout << '\n';
         }
         std::cout << "Inequalities:\n";
         std::set<Row<Integer>> all_seen;
         for ( std::size_t i = 0; i < ineqs.size(); ++i )
         {
            Row<Integer> rep = equations.empty() ? ineqs[i] : algorithm::normalize(ineqs[i], equations);
            const auto g = algorithm::gcd(rep);
            if ( g > 1 )
            {
               rep /= g;
            }
            const auto orbit = algorithm::getClass(rep, norm_maps, tag::facet{});
            std::cerr << "Class #" << (i + 1) << ": " << orbit.size() << " elements\n";
            for ( const auto& elem : orbit )
            {
               if ( all_seen.insert(elem).second )
               {
                  algorithm::prettyPrintln(std::cout, elem, names, "<=");
               }
            }
         }
         std::cerr << "Total: " << all_seen.size() << " inequalities across " << ineqs.size() << " classes\n";
         return 0;
      }

      Vertices<Integer> seeds;
      const auto c_v = toMatrix<Integer>(conv_int);
      const auto c_r = toMatrix<Integer>(cone_int);
      const auto c_h = toMatrix<Integer>(homog_int);
      seeds.insert(seeds.end(), c_v.cbegin(), c_v.cend());
      seeds.insert(seeds.end(), c_r.cbegin(), c_r.cend());
      seeds.insert(seeds.end(), c_h.cbegin(), c_h.cend());

      std::set<Row<Integer>> all_conv;
      std::set<Row<Integer>> all_cone;
      for ( std::size_t i = 0; i < seeds.size(); ++i )
      {
         Row<Integer> rep = seeds[i];
         const auto g = algorithm::gcd(rep);
         if ( g > 1 )
         {
            rep /= g;
         }
         const auto orbit = algorithm::getClass(rep, maps, tag::vertex{});
         std::cerr << "Class #" << (i + 1) << ": " << orbit.size() << " elements\n";
         for ( const auto& elem : orbit )
         {
            if ( elem.back() == 0 )
            {
               all_cone.insert(elem);
            }
            else
            {
               all_conv.insert(elem);
            }
         }
      }
      if ( !all_conv.empty() )
      {
         std::cout << "Vertices:\n";
         for ( const auto& v : all_conv )
         {
            algorithm::printFractional(std::cout, v);
            std::cout << '\n';
         }
      }
      if ( !all_cone.empty() )
      {
         std::cout << "Rays:\n";
         for ( auto r : all_cone )
         {
            r.pop_back();
            std::cout << r << '\n';
         }
      }
      std::cerr << "Total: " << (all_conv.size() + all_cone.size())
                << " elements across " << seeds.size() << " classes\n";
      return 0;
   }
   catch ( const std::exception& e )
   {
      std::cerr << "Exception caught: " << e.what() << '\n';
      return 1;
   }
   catch ( ... )
   {
      std::cerr << "Unknown exception caught in file " << __FILE__ << '\n';
      return 1;
   }
}
