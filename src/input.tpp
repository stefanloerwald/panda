
//-------------------------------------------------------------------------------//
// Author: Stefan Lörwald, Universität Heidelberg                                //
// License: CC BY-NC 4.0 http://creativecommons.org/licenses/by-nc/4.0/legalcode //
//-------------------------------------------------------------------------------//

#include "cast.h"

template <typename Integer>
std::tuple<panda::Vertices<Integer>, panda::Names, panda::Maps, panda::Inequalities<Integer>, std::vector<panda::algorithm::Permutation>> panda::input::verticesWithSymmetries(int argc, char** argv)
{
   const auto data = verticesWithSymmetries<int>(argc, argv);
   return std::make_tuple(cast<Integer>(std::get<0>(data)),
                          std::get<1>(data),
                          std::get<2>(data),
                          cast<Integer>(std::get<3>(data)),
                          std::get<4>(data));
}

template <typename Integer>
std::tuple<panda::Vertices<Integer>, panda::Names, panda::Maps, panda::Inequalities<Integer>> panda::input::vertices(int argc, char** argv)
{
   const auto data = verticesWithSymmetries<Integer>(argc, argv);
   return std::make_tuple(std::get<0>(data),
                          std::get<1>(data),
                          std::get<2>(data),
                          std::get<3>(data));
}

template <typename Integer>
std::tuple<panda::Inequalities<Integer>, panda::Names, panda::Maps, panda::Vertices<Integer>, std::vector<panda::algorithm::Permutation>> panda::input::inequalitiesWithSymmetries(int argc, char** argv)
{
   const auto data = inequalitiesWithSymmetries<int>(argc, argv);
   return std::make_tuple(cast<Integer>(std::get<0>(data)),
                          std::get<1>(data),
                          std::get<2>(data),
                          cast<Integer>(std::get<3>(data)),
                          std::get<4>(data));
}

template <typename Integer>
std::tuple<panda::Inequalities<Integer>, panda::Names, panda::Maps, panda::Vertices<Integer>> panda::input::inequalities(int argc, char** argv)
{
   const auto data = inequalitiesWithSymmetries<Integer>(argc, argv);
   return std::make_tuple(std::get<0>(data),
                          std::get<1>(data),
                          std::get<2>(data),
                          std::get<3>(data));
}

