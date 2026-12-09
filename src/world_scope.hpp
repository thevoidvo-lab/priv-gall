#pragma once
#include "notes.hpp"
#include <optional>
#include <unordered_map>
#include <mutex>

namespace sl {

class WorldScope {
public:
    WorldScope();
    
    // Called from storage hooks to track world identity
    void observe(void* storage, std::filesystem::path const& path);
    void forget(void* storage);
    
    // Get current unique world identity
    std::optional<WorldIdentity> unique() const;
    
    // Clear all tracked worlds
    void clear();
    
private:
    mutable std::mutex mutex_;
    std::unordered_map<void*, WorldIdentity> storageToWorld_;
    std::optional<WorldIdentity> currentWorld_;
};

std::filesystem::path worldDataRoot(std::filesystem::path const& modRoot, std::string const& worldPath);
std::filesystem::path persistentDataRoot(std::filesystem::path const& modRoot);

} // namespace sl