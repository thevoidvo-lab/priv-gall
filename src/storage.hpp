#pragma once
#include "notes.hpp"
#include <filesystem>
#include <vector>
#include <optional>
#include <string>
#include <memory>

namespace sl {

class Storage {
public:
    Storage();
    ~Storage();
    
    bool open(std::filesystem::path const& path);
    void close();
    
    bool saveNote(Note const& note);
    std::vector<Note> loadAllNotes();
    bool deleteNote(uint64_t id);
    
    bool setConfig(std::string const& key, std::string const& value);
    std::optional<std::string> getConfig(std::string const& key);
    
    bool cacheLyrics(std::string const& songHash, SongInfo const& song);
    std::optional<SongInfo> getCachedLyrics(std::string const& songHash);
    
private:
    struct Impl;
    std::unique_ptr<Impl> pimpl;
};

} // namespace sl