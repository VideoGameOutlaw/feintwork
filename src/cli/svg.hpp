// SVG drawings, in the engraved style of the project.
#pragma once
#include <string>
#include <vector>

#include "cgt/cgt.hpp"
#include "efg/game.hpp"
#include "nf/matrix.hpp"

namespace fw::svg {

std::string convergence(const std::string& title, const std::vector<std::pair<double, double>>& points);  // log-log
std::string tree(const Game& g, const Strategy& s);
std::string thermograph(const std::string& title, const Thermograph& t);
std::string best_response_2x2(const Bimatrix& g, const std::vector<Profile>& eqs);

}  // namespace fw::svg
