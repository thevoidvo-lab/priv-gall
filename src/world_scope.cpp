#include "world_scope.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sl {

WorldScope::WorldScope() {}

void WorldScope::observe(void* storage, std::filesystem::path const& path) {
    std::lock_guard lock(mutex_);
    if (!storage || path.empty()) return;
    
    WorldIdentity id;
    id.path = path.string();
    
    // Extract world name from path
    auto filename = path.filename().string();
    id.name = filename;
    
    // Try to read level.dat for seed/dimension
    // This is simplified - actual implementation would parse NBT
    std::filesystem::path levelDat = path / "level.dat";
    if (std::filesystem::exists(levelDat)) {
        // Parse NBT for seed and dimension
        // Placeholder
        id.seed = 0;
        id.dimension = 0;
    }
    
    storageToWorld_[storage] = id;
    currentWorld_ = id;
}

void WorldScope::forget(void* storage) {
    std::lock_guard lock(mutex_);
    if (!storage) return;
    storageToWorld_.erase(storage);
    
    // If we forgot the current world, clear it
    if (currentWorld_ && storageToWorld_.empty()) {
        currentWorld_.reset();
    }
}

std::optional<WorldIdentity> WorldScope::unique() const {
    std::lock_guard lock(mutex_);
    if (storageToWorld_.empty()) return {};
    
    // Check if all storages point to the same world
    auto it = storageToWorld_.begin();
    WorldIdentity first = it->second;
    for (++it; it != storageToWorld_.end(); ++it) {
        if (!(it->second == first)) return {};  // Multiple worlds - ambiguous
    }
    return first;
}

void WorldScope::clear() {
    std::lock_guard lock(mutex_);
    storageToWorld_.clear();
    currentWorld_.reset();
}

std::filesystem::path worldDataRoot(std::filesystem::path const& modRoot, std::string const& worldPath) {
    // Create per-world data directory
    // Hash the world path to avoid filesystem issues
    std::hash<std::string> hasher;
    size_t hash = hasher(worldPath);
    return modRoot / "worlds" / std::to_string(hash);
}

std::filesystem::path persistentDataRoot(std::filesystem::path const& modRoot) {
    return modRoot / "data";
}

} // namespace sl