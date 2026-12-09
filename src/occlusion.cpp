#include "occlusion.hpp"
#include <cmath>
#include <algorithm>

namespace sl {

// 3D DDA raycasting for voxel occlusion
double solidDistance(Vec eye, Vec ray, double maxDist, std::function<bool(int, int, int)> const& solidBlock) {
    if (!std::isfinite(ray.x) || !std::isfinite(ray.y) || !std::isfinite(ray.z)) return maxDist;
    double rayLen = std::sqrt(dot3(ray, ray));
    if (rayLen < 1e-7) return maxDist;
    
    Vec dir = ray * (1.0 / rayLen);
    
    // Current voxel
    int x = int(std::floor(eye.x));
    int y = int(std::floor(eye.y));
    int z = int(std::floor(eye.z));
    
    // Step direction
    int stepX = dir.x > 0 ? 1 : (dir.x < 0 ? -1 : 0);
    int stepY = dir.y > 0 ? 1 : (dir.y < 0 ? -1 : 0);
    int stepZ = dir.z > 0 ? 1 : (dir.z < 0 ? -1 : 0);
    
    // Distance to next voxel boundary
    double nextX = stepX > 0 ? (x + 1 - eye.x) / dir.x : (stepX < 0 ? (eye.x - x) / -dir.x : 1e30);
    double nextY = stepY > 0 ? (y + 1 - eye.y) / dir.y : (stepY < 0 ? (eye.y - y) / -dir.y : 1e30);
    double nextZ = stepZ > 0 ? (z + 1 - eye.z) / dir.z : (stepZ < 0 ? (eye.z - z) / -dir.z : 1e30);
    
    // Delta between voxel boundaries
    double deltaX = stepX != 0 ? 1.0 / std::abs(dir.x) : 1e30;
    double deltaY = stepY != 0 ? 1.0 / std::abs(dir.y) : 1e30;
    double deltaZ = stepZ != 0 ? 1.0 / std::abs(dir.z) : 1e30;
    
    double traveled = 0;
    int maxSteps = int(maxDist) + 10;
    
    for (int i = 0; i < maxSteps && traveled < maxDist; i++) {
        if (solidBlock(x, y, z)) {
            return traveled;
        }
        
        if (nextX < nextY) {
            if (nextX < nextZ) {
                traveled = nextX;
                nextX += deltaX;
                x += stepX;
            } else {
                traveled = nextZ;
                nextZ += deltaZ;
                z += stepZ;
            }
        } else {
            if (nextY < nextZ) {
                traveled = nextY;
                nextY += deltaY;
                y += stepY;
            } else {
                traveled = nextZ;
                nextZ += deltaZ;
                z += stepZ;
            }
        }
    }
    
    return maxDist;
}

bool isObstructed(Vec from, Vec to, std::function<bool(int, int, int)> const& solidBlock) {
    Vec ray = to - from;
    double dist = solidDistance(from, ray, std::sqrt(dot3(ray, ray)) + 0.01, solidBlock);
    return dist < std::sqrt(dot3(ray, ray)) - 0.01;
}

} // namespace sl