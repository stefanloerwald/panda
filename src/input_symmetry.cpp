
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "input_symmetry.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

#include "input_common.h"
#include "input_keywords.h"
#include "istream_peek_line.h"

using namespace panda;

namespace
{
   algorithm::Permutation parseCycleLine(const std::string& line, std::size_t degree);
   algorithm::Permutation parseImageLine(const std::string& line, std::size_t degree);
}

std::vector<std::string> panda::input::implementation::symmetryLines(std::istream& stream)
{
   std::vector<std::string> lines;
   std::string token;
   if ( !std::getline(stream, token) || !isKeywordSymmetries(trimWhitespace(token)) )
   {
      throw std::invalid_argument("Cannot read symmetries: file is at an invalid position.");
   }
   while ( stream && !isKeyword(trimWhitespace(peekLine(stream))) )
   {
      std::string line;
      if ( !std::getline(stream, line) )
      {
         break;
      }
      line = trimWhitespace(line);
      if ( !line.empty() )
      {
         lines.push_back(std::move(line));
      }
   }
   if ( stream && isKeywordEnd(firstWord(peekLine(stream))) )
   {
      std::getline(stream, token);
   }
   return lines;
}

std::vector<algorithm::Permutation> panda::input::implementation::parseSymmetries(
   const std::vector<std::string>& lines,
   const std::size_t degree)
{
   std::vector<algorithm::Permutation> gens;
   if ( lines.empty() )
   {
      return gens;
   }
   if ( degree == 0 )
   {
      throw std::invalid_argument("Cannot define permutation symmetries on an empty generator set.");
   }
   gens.reserve(lines.size());
   for ( std::size_t i = 0; i < lines.size(); ++i )
   {
      const std::string& line = lines[i];
      algorithm::Permutation perm = (line.find('(') != std::string::npos)
         ? parseCycleLine(line, degree)
         : parseImageLine(line, degree);
      if ( !algorithm::isIdentityPermutation(perm) )
      {
         gens.push_back(std::move(perm));
      }
   }
   return gens;
}

void panda::input::implementation::permuteSymmetriesForOrder(
   std::vector<algorithm::Permutation>& gens,
   const std::vector<std::size_t>& order)
{
   if ( gens.empty() || order.empty() )
   {
      return;
   }
   const std::size_t m = order.size();
   std::vector<std::uint32_t> old_to_new(m, 0u);
   for ( std::size_t new_i = 0; new_i < m; ++new_i )
   {
      old_to_new[order[new_i]] = static_cast<std::uint32_t>(new_i);
   }
   for ( std::size_t gi = 0; gi < gens.size(); ++gi )
   {
      const algorithm::Permutation& old_p = gens[gi];
      if ( old_p.size() != m )
      {
         continue;
      }
      algorithm::Permutation new_p(m, 0u);
      for ( std::size_t new_i = 0; new_i < m; ++new_i )
      {
         const std::size_t old_i = order[new_i];
         new_p[new_i] = old_to_new[old_p[old_i]];
      }
      gens[gi] = std::move(new_p);
   }
}

namespace
{
   algorithm::Permutation parseCycleLine(const std::string& line, const std::size_t degree)
   {
      algorithm::Permutation perm = algorithm::identityPermutation(degree);
      std::vector<bool> touched(degree, false);
      std::size_t pos = 0;
      while ( pos < line.size() )
      {
         while ( pos < line.size() && std::isspace(static_cast<unsigned char>(line[pos])) != 0 )
         {
            ++pos;
         }
         if ( pos >= line.size() )
         {
            break;
         }
         if ( line[pos] != '(' )
         {
            throw std::invalid_argument("Invalid cycle syntax in symmetry \"" + line + "\": expected '('.");
         }
         const std::size_t close = line.find(')', pos + 1);
         if ( close == std::string::npos )
         {
            throw std::invalid_argument("Invalid cycle syntax in symmetry \"" + line + "\": missing ')'.");
         }
         std::string inside = line.substr(pos + 1, close - pos - 1);
         std::replace(inside.begin(), inside.end(), ',', ' ');
         std::istringstream ss(inside);
         std::vector<std::size_t> cycle;
         long long val = 0;
         while ( ss >> val )
         {
            if ( val < 1 || static_cast<std::size_t>(val) > degree )
            {
               throw std::invalid_argument("Cycle index " + std::to_string(val) +
                                           " out of 1-based range [1, " + std::to_string(degree) +
                                           "] in symmetry \"" + line + "\".");
            }
            const std::size_t idx = static_cast<std::size_t>(val - 1);
            if ( touched[idx] )
            {
               throw std::invalid_argument("Cycles are not disjoint at index " + std::to_string(val) +
                                           " in symmetry \"" + line + "\".");
            }
            touched[idx] = true;
            cycle.push_back(idx);
         }
         if ( !ss.eof() )
         {
            throw std::invalid_argument("Invalid number in cycle symmetry \"" + line + "\".");
         }
         if ( cycle.size() >= 2u )
         {
            for ( std::size_t k = 0; k + 1 < cycle.size(); ++k )
            {
               perm[cycle[k]] = static_cast<std::uint32_t>(cycle[k + 1]);
            }
            perm[cycle.back()] = static_cast<std::uint32_t>(cycle.front());
         }
         pos = close + 1;
      }
      return perm;
   }

   algorithm::Permutation parseImageLine(const std::string& line, const std::size_t degree)
   {
      std::istringstream ss(line);
      std::vector<long long> raw;
      raw.reserve(degree);
      long long val = 0;
      while ( ss >> val )
      {
         raw.push_back(val);
      }
      if ( !ss.eof() )
      {
         throw std::invalid_argument("Invalid entry in permutation \"" + line + "\".");
      }
      if ( raw.size() != degree )
      {
         throw std::invalid_argument("Permutation has " + std::to_string(raw.size()) +
                                     " entries, expected " + std::to_string(degree) + ".");
      }
      long long min_v = raw.front();
      long long max_v = raw.front();
      for ( std::size_t i = 1; i < raw.size(); ++i )
      {
         min_v = std::min(min_v, raw[i]);
         max_v = std::max(max_v, raw[i]);
      }
      long long offset = 0;
      if ( min_v == 0 && max_v == static_cast<long long>(degree) - 1 )
      {
         offset = 0;
      }
      else if ( min_v == 1 && max_v == static_cast<long long>(degree) )
      {
         offset = 1;
      }
      else
      {
         throw std::invalid_argument("Permutation values out of range in \"" + line + "\".");
      }
      algorithm::Permutation perm(degree, 0u);
      std::vector<bool> seen(degree, false);
      for ( std::size_t i = 0; i < degree; ++i )
      {
         const std::size_t img = static_cast<std::size_t>(raw[i] - offset);
         if ( img >= degree || seen[img] )
         {
            throw std::invalid_argument("Permutation is not a bijection in \"" + line + "\".");
         }
         seen[img] = true;
         perm[i] = static_cast<std::uint32_t>(img);
      }
      return perm;
   }
}
