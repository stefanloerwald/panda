
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "input_map.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "algorithm_integer_operations.h"
#include "input_common.h"
#include "input_keywords.h"
#include "istream_peek_line.h"

using namespace panda;

namespace
{
   struct RationalTerm
   {
      Index index;
      Factor num;
      Factor den;

      RationalTerm(Index idx, Factor n, Factor d)
      :
         index(idx),
         num(n),
         den(d)
      {
         const Factor g = algorithm::gcd(num, den);
         if ( g > 1 )
         {
            num /= g;
            den /= g;
         }
      }
   };

   using RationalImage = std::vector<RationalTerm>;

   RationalImage parseRationalImage(const std::string&, const Names&);
   Map map(std::istream&, const Names&);
}

Maps panda::input::implementation::maps(std::istream& stream, const Names& names)
{
   Maps maps;
   std::string token;
   if ( !std::getline(stream, token) || !isKeywordMaps(trimWhitespace(token)) )
   {
      throw std::invalid_argument("Cannot read maps: file is at an invalid position.");
   }
   while ( stream && !isKeyword(trimWhitespace(peekLine(stream))) )
   {
      if ( trimWhitespace(peekLine(stream)).empty() )
      {
         std::getline(stream, token);
         continue;
      }
      try
      {
         auto parsed_map = ::map(stream, names);
         if ( !parsed_map.empty() &&
              !(parsed_map.size() == 1u) &&
              !std::all_of(parsed_map.cbegin(), parsed_map.cend() - 1, [](const Image& i){ return i.empty(); }) )
         {
            maps.push_back(std::move(parsed_map));
         }
         skipWhitespace(stream);
         skipEndOfLine(stream);
      }
      catch ( const std::exception& e )
      {
         throw std::invalid_argument("The error " + std::string(e.what()) + " occured in map #" + std::to_string(maps.size() + 1) + ".");
      }
   }
   if ( stream && isKeywordEnd(firstWord(peekLine(stream))) )
   {
      std::getline(stream, token);
   }
   return maps;
}

namespace
{
   Factor parsePositiveDenominator(const std::string& den_str, const std::string& full_token)
   {
      if ( den_str.empty() )
      {
         throw std::invalid_argument("Missing denominator in \"" + full_token + "\" of a map.");
      }
      for ( std::size_t i = 0; i < den_str.size(); ++i )
      {
         if ( std::isdigit(static_cast<unsigned char>(den_str[i])) == 0 )
         {
            throw std::invalid_argument("Invalid denominator \"" + den_str + "\" in \"" + full_token + "\" of a map.");
         }
      }
      std::istringstream ss(den_str);
      Factor den = 0;
      if ( !(ss >> den) || den <= 0 )
      {
         throw std::invalid_argument("Division by zero or invalid denominator in \"" + full_token + "\" of a map.");
      }
      return den;
   }

   Index lookupVariableIndex(const std::string& var_name, const Names& names, const std::string& full_token)
   {
      const auto it = std::find(names.cbegin(), names.cend(), var_name);
      if ( it == names.cend() )
      {
         throw std::invalid_argument("In \"" + full_token + "\" of a map, the token \"" + var_name + "\" is not a variable.");
      }
      return static_cast<Index>(it - names.cbegin());
   }

   RationalTerm parseSignedSubterm(const std::string& sub, const Names& names, const std::string& full_token)
   {
      if ( sub.empty() || sub == "+" || sub == "-" )
      {
         throw std::invalid_argument("Invalid empty term in \"" + full_token + "\" of a map.");
      }
      std::size_t pos = 0;
      Factor sgn = 1;
      if ( sub[pos] == '+' )
      {
         ++pos;
      }
      else if ( sub[pos] == '-' )
      {
         sgn = -1;
         ++pos;
      }

      const std::size_t num_start = pos;
      while ( pos < sub.size() && std::isdigit(static_cast<unsigned char>(sub[pos])) != 0 )
      {
         ++pos;
      }
      const bool has_num = (pos > num_start);
      Factor num = 1;
      if ( has_num )
      {
         std::istringstream ns(sub.substr(num_start, pos - num_start));
         if ( !(ns >> num) )
         {
            throw std::invalid_argument("Invalid integer coefficient in \"" + full_token + "\" of a map.");
         }
      }
      num *= sgn;

      if ( pos == sub.size() )
      {
         // Pure integer constant
         return RationalTerm(names.size(), num, 1);
      }

      if ( sub[pos] == '/' )
      {
         if ( !has_num )
         {
            throw std::invalid_argument("Missing numerator before '/' in \"" + full_token + "\" of a map.");
         }
         ++pos;
         const std::size_t den_start = pos;
         while ( pos < sub.size() && std::isdigit(static_cast<unsigned char>(sub[pos])) != 0 )
         {
            ++pos;
         }
         const Factor den = parsePositiveDenominator(sub.substr(den_start, pos - den_start), full_token);
         if ( pos == sub.size() )
         {
            // Pure rational constant p/q
            return RationalTerm(names.size(), num, den);
         }
         if ( sub[pos] == '*' )
         {
            ++pos;
         }
         const std::string var_name = sub.substr(pos);
         return RationalTerm(lookupVariableIndex(var_name, names, full_token), num, den);
      }

      if ( has_num && sub[pos] == '*' )
      {
         ++pos;
      }
      const std::string rest = sub.substr(pos);
      const auto exact_it = std::find(names.cbegin(), names.cend(), rest);
      if ( exact_it != names.cend() )
      {
         return RationalTerm(static_cast<Index>(exact_it - names.cbegin()), num, 1);
      }

      const std::size_t slash_pos = rest.find('/');
      if ( slash_pos != std::string::npos )
      {
         const std::string var_name = rest.substr(0, slash_pos);
         const auto var_it = std::find(names.cbegin(), names.cend(), var_name);
         if ( var_it != names.cend() )
         {
            const Factor den = parsePositiveDenominator(rest.substr(slash_pos + 1), full_token);
            return RationalTerm(static_cast<Index>(var_it - names.cbegin()), num, den);
         }
      }

      throw std::invalid_argument("In \"" + full_token + "\" of a map, the token \"" + rest + "\" is not a variable.");
   }

   /// Parses a string of the form x1-2x3+4x4-1, x/2+y/2, 1/2x-3/4y+1/2, or similar.
   RationalImage parseRationalImage(const std::string& token, const Names& names)
   {
      if ( token.empty() )
      {
         throw std::invalid_argument("Invalid token (is empty).");
      }
      RationalImage result;
      std::size_t pos = 0;
      while ( pos < token.size() )
      {
         const std::size_t next_sign = token.find_first_of("+-", pos + 1);
         const std::size_t len = (next_sign == std::string::npos) ? (token.size() - pos) : (next_sign - pos);
         result.push_back(parseSignedSubterm(token.substr(pos, len), names, token));
         pos += len;
      }
      return result;
   }

   Map map(std::istream& stream, const Names& names)
   {
      using namespace input;
      std::vector<RationalImage> raw_images(names.size());
      skipWhitespace(stream);
      std::size_t index{0};
      while ( stream && !isEndOfLine(stream) && !isEndOfFile(stream) && index < raw_images.size() )
      {
         std::string token;
         stream >> token;
         raw_images[index] = parseRationalImage(token, names);
         ++index;
      }
      if ( index == 0 )
      {
         return Map{};
      }

      Factor lcm_den = 1;
      for ( const auto& rimg : raw_images )
      {
         for ( const auto& rt : rimg )
         {
            lcm_den = algorithm::lcm(lcm_den, rt.den);
         }
      }

      Map result(names.size());
      Factor all_gcd = lcm_den;
      for ( std::size_t i = 0; i < names.size(); ++i )
      {
         Image img;
         img.reserve(raw_images[i].size());
         for ( const auto& rt : raw_images[i] )
         {
            const Factor scaled = rt.num * (lcm_den / rt.den);
            if ( lcm_den == 1 )
            {
               img.push_back(std::make_pair(rt.index, scaled));
               all_gcd = algorithm::gcd(all_gcd, scaled);
            }
            else if ( scaled != 0 )
            {
               // Merge duplicate variable terms in rational expressions (e.g. x/2+x/2)
               auto existing = std::find_if(img.begin(), img.end(), [&](const Term& t) { return t.first == rt.index; });
               if ( existing != img.end() )
               {
                  existing->second += scaled;
                  if ( existing->second == 0 )
                  {
                     img.erase(existing);
                  }
               }
               else
               {
                  img.push_back(std::make_pair(rt.index, scaled));
               }
            }
         }
         if ( lcm_den > 1 )
         {
            for ( const auto& t : img )
            {
               all_gcd = algorithm::gcd(all_gcd, t.second);
            }
         }
         result[i] = std::move(img);
      }
      result.push_back({std::make_pair(names.size(), lcm_den)});
      if ( lcm_den > 1 && all_gcd > 1 )
      {
         for ( auto& img : result )
         {
            for ( auto& t : img )
            {
               t.second /= all_gcd;
            }
         }
      }
      return result;
   }
}

