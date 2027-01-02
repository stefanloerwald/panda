
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "testing_gear.h"

#include "input_detection.h"
#include "input_method.h"
#include "sampling.h"

#include <cstring>

using namespace panda;

namespace
{
   void testContainsMultipleFilenames();
   void testGetFilename();
   void testGetInputOrder();
   void testGetMethod();
}

int main()
try
{
   testContainsMultipleFilenames();
   testGetFilename();
   testGetInputOrder();
   testGetMethod();
}
catch ( const TestingGearException& e )
{
   std::cerr << e.what() << "\n";
   return 1;
}

namespace
{
   void testContainsMultipleFilenames()
   {
      char** argv = new char*[5];
      argv[0] = nullptr;
      argv[1] = new char[3];
      argv[2] = new char[4];
      argv[3] = new char[6];
      argv[4] = new char[6];
      strcpy(argv[1], "-i");
      strcpy(argv[2], "bad");
      strcpy(argv[3], "file1");
      strcpy(argv[4], "file2");
      ASSERT_ANY_EXCEPTION(getFilename(5, argv), "Two filenames supplied, ambiguity.");
      delete [] argv[4];
      delete [] argv[3];
      delete [] argv[2];
      delete [] argv[1];
      delete [] argv;
   }
   void testGetFilename()
   {
      char** argv = new char*[4];
      argv[0] = nullptr;
      argv[1] = new char[3];
      strcpy(argv[1], "-i");
      argv[2] = new char[4];
      strcpy(argv[2], "bad");
      argv[3] = new char[6];
      strcpy(argv[3], "file1");
      ASSERT(getFilename(3, argv) == "", "No filename supplied.");
      ASSERT(getFilename(4, argv) == "file1", "One filename supplied.");
      delete [] argv[3];
      delete [] argv[2];
      delete [] argv[1];
      delete [] argv;

      char prog[] = "panda";
      char opt_m[] = "-m=ad";
      char opt_k[] = "-k=known.txt";
      char opt_e[] = "-e";
      char file[] = "file1";
      char* eq_argv[6] = {prog, opt_m, opt_k, opt_e, file};
      ASSERT(getFilename(5, eq_argv) == "file1", "Short options with '=' and '-e' must not swallow filename.");
   }
   void testGetInputOrder()
   {
      auto check = [](const char* arg, const InputOrder expected)
      {
         char flag[] = "-s";
         char val[64];
         strcpy(val, arg);
         char* argv[3] = {nullptr, flag, val};
         ASSERT(getInputOrder(3, argv) == expected, "InputOrder parsing mismatch.");
      };
      char prog[] = "panda";
      char* default_argv[1] = {prog};
      ASSERT(getInputOrder(1, default_argv) == InputOrder::Auto, "Default input order should be Auto.");
      check("auto", InputOrder::Auto);
      check("none", InputOrder::NoSorting);
      check("no_sorting", InputOrder::NoSorting);
      check("clustered", InputOrder::ClusteredMode);
      check("mode", InputOrder::ClusteredMode);
      check("support", InputOrder::SupportBlock);
      check("block", InputOrder::SupportBlock);
      check("lex_asc", InputOrder::LexicographicAscending);
      check("lex_desc", InputOrder::LexicographicDescending);
      check("nz_asc", InputOrder::NonZeroEntriesAscending);
      check("nz_desc", InputOrder::NonZeroEntriesDescending);
      check("rev", InputOrder::Reverse);
   }

   void testGetMethod()
   {
      auto check = [](const char* arg, const Method expected)
      {
         char flag[] = "-m";
         char val[64];
         strcpy(val, arg);
         char* argv[3] = {nullptr, flag, val};
         ASSERT(input::method(3, argv) == expected, "Method parsing mismatch.");
      };
      char prog[] = "panda";
      char* default_argv[1] = {prog};
      ASSERT(input::method(1, default_argv) == Method::AdjacencyDecomposition, "Default method should be AdjacencyDecomposition.");
      check("ad", Method::AdjacencyDecomposition);
      check("adjacency-decomposition", Method::AdjacencyDecomposition);
      check("adjacency_decomposition", Method::AdjacencyDecomposition);
      check("dd", Method::DoubleDescription);
      check("double-description", Method::DoubleDescription);
      check("double_description", Method::DoubleDescription);
      check("rad", Method::RecursiveAdjacencyDecomposition);
      check("recursive-adjacency-decomposition", Method::RecursiveAdjacencyDecomposition);
      check("recursive_adjacency_decomposition", Method::RecursiveAdjacencyDecomposition);
      check("auto", Method::Auto);

      ASSERT(!input::hasExplicitMethod(1, default_argv), "Default argv should not report explicit method.");
      char eq_arg[] = "--method=rad";
      char* eq_argv[2] = {prog, eq_arg};
      ASSERT(input::method(2, eq_argv) == Method::RecursiveAdjacencyDecomposition, "--method=rad parsing mismatch.");
      ASSERT(input::hasExplicitMethod(2, eq_argv), "--method=rad should report explicit method.");

      // --sampling and --sampling-cutoff must coexist cleanly with getInputOrder and getFilename
      char samp_arg[] = "--sampling";
      char cut_arg[] = "--sampling-cutoff=60";
      char file_arg[] = "problem.ext";
      char* samp_argv[4] = {prog, samp_arg, cut_arg, file_arg};
      ASSERT(sampling::enabled(4, samp_argv), "sampling::enabled failed.");
      ASSERT(sampling::cutoff(4, samp_argv) == 60u, "sampling::cutoff failed.");
      ASSERT(getInputOrder(4, samp_argv) == InputOrder::Auto, "getInputOrder must ignore --sampling flags.");
      ASSERT(getFilename(4, samp_argv) == "problem.ext", "getFilename with --sampling flags failed.");

      // -e / --expand must select OperationMode::Expand without consuming filename
      char exp_arg[] = "-e";
      char* exp_argv[3] = {prog, exp_arg, file_arg};
      ASSERT(detectOperationMode(3, exp_argv) == OperationMode::Expand, "detectOperationMode(-e) failed.");
      ASSERT(getFilename(3, exp_argv) == "problem.ext", "getFilename(-e) failed.");

      char bad_flag[] = "-m";
      char bad_val[] = "unknown";
      char* bad_argv[3] = {prog, bad_flag, bad_val};
      ASSERT_ANY_EXCEPTION(input::method(3, bad_argv), "Unknown method should throw.");
   }
}

