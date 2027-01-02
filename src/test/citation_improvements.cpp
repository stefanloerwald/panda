
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "algorithm_fourier_motzkin_elimination.h"
#include "algorithm_recursive_adjacency_decomposition.h"
#include "algorithm_row_operations.h"
#include "help.h"
#include "input.h"
#include "method_expand.h"
#include "method_facet_enumeration.h"
#include "method_vertex_enumeration.h"

using namespace panda;

namespace
{
   struct TempFile
   {
      std::string path;
      explicit TempFile(const std::string& p, const std::string& contents)
      :
         path(p)
      {
         std::ofstream out(path.c_str());
         out << contents;
      }
      ~TempFile()
      {
         std::remove(path.c_str());
      }
   };

   struct CaptureStdout
   {
      std::ostringstream oss;
      std::streambuf* old_cout;
      CaptureStdout()
      :
         oss(),
         old_cout(std::cout.rdbuf(oss.rdbuf()))
      {
      }
      ~CaptureStdout()
      {
         std::cout.rdbuf(old_cout);
      }
      CaptureStdout(const CaptureStdout&) = delete;
      CaptureStdout& operator=(const CaptureStdout&) = delete;
   };

   void testKnownFacetsRestartWithEquationsAndReducedOutput();
   void testKnownVerticesRestartFromHomogeneousOutput();
   void testVertexPermutationsImageAndCycleUnderSorting();
   void testExpandModeFacetsAndVertices();
   void testAutoMethod();
   void testAdjacencySampling();
   void testHelpCommands();
}

int main()
try
{
   SILENCE_CERR();
   testKnownFacetsRestartWithEquationsAndReducedOutput();
   testKnownVerticesRestartFromHomogeneousOutput();
   testVertexPermutationsImageAndCycleUnderSorting();
   testExpandModeFacetsAndVertices();
   testAutoMethod();
   testAdjacencySampling();
   testHelpCommands();
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

namespace
{
   void testKnownFacetsRestartWithEquationsAndReducedOutput()
   {
      // 2-simplex embedded in 3D (x + y + z = 1, x,y,z >= 0) with S_3 symmetry -> 1 facet class
      const TempFile prob(
         "/tmp/panda_test_simplex_eq.ext",
         "Names:\n"
         "x y z\n"
         "Maps:\n"
         "y x z\n"
         "x z y\n"
         "Vertices:\n"
         "1 0 0\n"
         "0 1 0\n"
         "0 0 1\n");

      std::string first_stdout;
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-m";
         char p2[] = "ad";
         char p3[] = "-t";
         char p4[] = "2";
         char p5[128];
         std::strcpy(p5, prob.path.c_str());
         char* argv[6] = {p0, p1, p2, p3, p4, p5};
         ASSERT(method::facetEnumeration(6, argv) == 0, "Initial AD run failed.");
         first_stdout = cap.oss.str();
      }
      ASSERT(first_stdout.find("Equations:") != std::string::npos, "Expected Equations section.");
      ASSERT(first_stdout.find("Reduced Inequalities:") != std::string::npos, "Expected Reduced Inequalities section.");

      // Pass PANDA's own stdout directly back via -k to both -m ad and -m rad
      const TempFile known_file("/tmp/panda_test_simplex_known.out", first_stdout);
      for ( const char* m_str : {"ad", "rad"} )
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-m";
         char p2[16];
         std::strcpy(p2, m_str);
         char p3[] = "-k";
         char p4[128];
         std::strcpy(p4, known_file.path.c_str());
         char p5[128];
         std::strcpy(p5, prob.path.c_str());
         char* argv[6] = {p0, p1, p2, p3, p4, p5};
         ASSERT(method::facetEnumeration(6, argv) == 0, "Restart with -k on Equations + Reduced Inequalities failed.");
         ASSERT(cap.oss.str().find("Reduced Inequalities:") != std::string::npos, "Missing Reduced Inequalities on restart.");
      }
   }

   void testKnownVerticesRestartFromHomogeneousOutput()
   {
      // 3-cube H-description with symmetry -> 1 vertex class; restart from AD's "Reduced Vertices / Rays:" output
      const TempFile prob(
         "/tmp/panda_test_cube_ieq.ieq",
         "Names:\n"
         "x y z\n"
         "Maps:\n"
         "1-x y z\n"
         "y z x\n"
         "Inequalities:\n"
         "-x <= 0\n"
         "x <= 1\n"
         "-y <= 0\n"
         "y <= 1\n"
         "-z <= 0\n"
         "z <= 1\n");

      std::string ad_out;
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-m";
         char p2[] = "ad";
         char p3[] = "-t";
         char p4[] = "4";
         char p5[128];
         std::strcpy(p5, prob.path.c_str());
         char* argv[6] = {p0, p1, p2, p3, p4, p5};
         ASSERT(method::vertexEnumeration(6, argv) == 0, "Initial H->V AD run failed.");
         ad_out = cap.oss.str();
      }
      ASSERT(ad_out.find("Reduced Vertices / Rays:") != std::string::npos, "Expected Reduced Vertices / Rays header.");

      // Duplicate the known vertex lines several times to stress concurrent async seeding in AD
      std::string multi_known = ad_out;
      for ( int k = 0; k < 10; ++k )
      {
         multi_known += " 1 1 1 1\n 0 0 0 1\n 1 0 1 1\n";
      }
      const TempFile known_v("/tmp/panda_test_cube_known_v.out", multi_known);

      for ( const char* m_str : {"ad", "rad"} )
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-m";
         char p2[16];
         std::strcpy(p2, m_str);
         char p3[] = "-t";
         char p4[4];
         std::strcpy(p4, (std::strcmp(m_str, "rad") == 0) ? "4" : "1");
         char p5[] = "-k";
         char p6[128];
         std::strcpy(p6, known_v.path.c_str());
         char p7[128];
         std::strcpy(p7, prob.path.c_str());
         char* argv[8] = {p0, p1, p2, p3, p4, p5, p6, p7};
         ASSERT(method::vertexEnumeration(8, argv) == 0, "H->V restart with homogeneous Vertices / Rays failed.");
      }
   }

   void testVertexPermutationsImageAndCycleUnderSorting()
   {
      // 3-cube with full B_3 symmetry given via VERTEX_PERMUTATIONS (0-based image lists)
      // Must yield exactly 1 facet class regardless of input sorting (-s rev, -s lex_desc, -s auto)
      const TempFile vp_file(
         "/tmp/panda_test_cube_vp.ext",
         "Names:\n"
         "x y z\n"
         "Vertices:\n"
         "0 0 0\n"
         "0 0 1\n"
         "0 1 0\n"
         "0 1 1\n"
         "1 0 0\n"
         "1 0 1\n"
         "1 1 0\n"
         "1 1 1\n"
         "VERTEX_PERMUTATIONS:\n"
         "1 0 3 2 5 4 7 6\n"
         "0 2 1 3 4 6 5 7\n"
         "0 1 4 5 2 3 6 7\n");

      // Same symmetry group in 1-based GAP disjoint cycle notation under SYMMETRIES:
      const TempFile cyc_file(
         "/tmp/panda_test_cube_cyc.ext",
         "Names:\n"
         "x y z\n"
         "Vertices:\n"
         "0 0 0\n"
         "0 0 1\n"
         "0 1 0\n"
         "0 1 1\n"
         "1 0 0\n"
         "1 0 1\n"
         "1 1 0\n"
         "1 1 1\n"
         "Symmetries:\n"
         "(1,2)(3,4)(5,6)(7,8)\n"
         "(2,3)(6,7)\n"
         "(3,5)(4,6)\n");

      for ( const std::string& fpath : {vp_file.path, cyc_file.path} )
      {
         for ( const char* sort_opt : {"none", "rev", "lex_desc", "auto"} )
         {
            CaptureStdout cap;
            char p0[] = "panda";
            char p1[] = "-s";
            char p2[32];
            std::strcpy(p2, sort_opt);
            char p3[128];
            std::strcpy(p3, fpath.c_str());
            char* argv[4] = {p0, p1, p2, p3};
            // Notice we do NOT even pass -m rad: default method auto-routes to RAD when Symmetries exist!
            ASSERT(method::facetEnumeration(4, argv) == 0, "Facet enumeration with VertexPermutations/Symmetries failed.");
            std::istringstream iss(cap.oss.str());
            std::string line;
            std::size_t ineq_lines = 0;
            bool saw_header = false;
            while ( std::getline(iss, line) )
            {
               if ( line == "Reduced Inequalities:" )
               {
                  saw_header = true;
               }
               else if ( saw_header && !line.empty() )
               {
                  ++ineq_lines;
               }
            }
            ASSERT(saw_header && ineq_lines == 1u, "3-cube under full B_3 VertexPermutations must have 1 facet class.");
         }
      }
   }

   void testExpandModeFacetsAndVertices()
   {
      // 1. Expand 1 reduced facet orbit of the 3-cube under B_3 Maps to all 6 facets
      const TempFile red_ieq(
         "/tmp/panda_test_cube_expand.ieq",
         "Names:\n"
         "x y z\n"
         "Maps:\n"
         "1-x y z\n"
         "y z x\n"
         "Reduced Inequalities:\n"
         "-x <= 0\n");
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "--expand";
         char p2[128];
         std::strcpy(p2, red_ieq.path.c_str());
         char* argv[3] = {p0, p1, p2};
         ASSERT(method::expand(3, argv) == 0, "--expand on reduced inequalities failed.");
         std::istringstream iss(cap.oss.str());
         std::string line;
         std::size_t expanded_count = 0;
         while ( std::getline(iss, line) )
         {
            if ( !line.empty() && line != "Inequalities:" )
            {
               ++expanded_count;
            }
         }
         ASSERT(expanded_count == 6u, "3-cube --expand must unpack 1 facet orbit back to all 6 facets.");
      }

      // 2. Expand 1 reduced vertex orbit of the 3-cube under B_3 Maps to all 8 vertices
      const TempFile red_vrt(
         "/tmp/panda_test_cube_expand.ext",
         "Names:\n"
         "x y z\n"
         "Maps:\n"
         "1-x y z\n"
         "y z x\n"
         "Reduced Vertices:\n"
         "0 0 0\n");
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-e";
         char p2[128];
         std::strcpy(p2, red_vrt.path.c_str());
         char* argv[3] = {p0, p1, p2};
         ASSERT(method::expand(3, argv) == 0, "-e on reduced vertices failed.");
         std::istringstream iss(cap.oss.str());
         std::string line;
         std::size_t expanded_verts = 0;
         while ( std::getline(iss, line) )
         {
            if ( !line.empty() && line != "Vertices:" )
            {
               ++expanded_verts;
            }
         }
         ASSERT(expanded_verts == 8u, "3-cube -e must unpack 1 vertex orbit back to all 8 vertices.");
      }
   }

   void testAutoMethod()
   {
      // Test -m auto on asymmetric single-threaded file
      const TempFile sq(
         "/tmp/panda_test_auto_sq.ieq",
         "Names:\n"
         "x y\n"
         "Inequalities:\n"
         "-x <= 0\n"
         "x <= 1\n"
         "-y <= 0\n"
         "y <= 1\n");
      CaptureStdout cap;
      char p0[] = "panda";
      char p1[] = "-m";
      char p2[] = "auto";
      char p3[] = "-t";
      char p4[] = "1";
      char p5[128];
      std::strcpy(p5, sq.path.c_str());
      char* argv[6] = {p0, p1, p2, p3, p4, p5};
      ASSERT(method::vertexEnumeration(6, argv) == 0, "-m auto vertex enumeration failed.");
      ASSERT(cap.oss.str().find("Vertices:") != std::string::npos, "-m auto on 1-thread asymmetric square should dispatch to DD.");
   }

   void testAdjacencySampling()
   {
      // 4D hypercube (16 vertices) with --sampling --sampling-cutoff=8 and full symmetry -> recovers the 1 class
      const TempFile cube4(
         "/tmp/panda_test_sampling_cube4.ext",
         "Names:\n"
         "x0 x1 x2 x3\n"
         "Maps:\n"
         "1-x0 x1 x2 x3\n"
         "x1 x2 x3 x0\n"
         "Vertices:\n"
         "0 0 0 0\n0 0 0 1\n0 0 1 0\n0 0 1 1\n"
         "0 1 0 0\n0 1 0 1\n0 1 1 0\n0 1 1 1\n"
         "1 0 0 0\n1 0 0 1\n1 0 1 0\n1 0 1 1\n"
         "1 1 0 0\n1 1 0 1\n1 1 1 0\n1 1 1 1\n");

      CaptureStdout cap;
      char p0[] = "panda";
      char p1[] = "--sampling";
      char p2[] = "--sampling-cutoff=4";
      char p3[] = "-t";
      char p4[] = "2";
      char p5[128];
      std::strcpy(p5, cube4.path.c_str());
      char* argv[6] = {p0, p1, p2, p3, p4, p5};
      ASSERT(method::facetEnumeration(6, argv) == 0, "--sampling facet enumeration failed.");
      ASSERT(cap.oss.str().find("Reduced Inequalities:") != std::string::npos, "Expected Reduced Inequalities from --sampling.");
   }

   void testHelpCommands()
   {
      for ( const char* topic : {"known-data", "known-facets", "sampling", "expand", "method"} )
      {
         CaptureStdout cap;
         char p0[] = "panda";
         char p1[] = "-h";
         char p2[32];
         std::strcpy(p2, topic);
         char* argv[3] = {p0, p1, p2};
         ASSERT(help::command(3, argv) == 0, std::string("help::command failed for ") + topic);
         ASSERT(!cap.oss.str().empty(), "Help output should not be empty.");
      }
   }
}
