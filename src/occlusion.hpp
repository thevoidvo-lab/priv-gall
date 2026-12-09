#pragma once
#include "notes.hpp"
#include <functional>

namespace sl {

// Raycast for solid voxel occlusion
double solidDistance(Vec eye, Vec ray, double maxDist, std::function<bool(int, int, int)> const& solidBlock);

// Check if a point is obstructed by solid blocks
bool isObstructed(Vec from, Vec to, std::function<bool(int, int, int)> const& solidBlock);

} // namespace sl