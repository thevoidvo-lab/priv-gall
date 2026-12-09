#include "storage.hpp"
#include "notes.hpp"
#include "world_scope.hpp"
#include <sqlite3.h>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <sstream>

namespace sl {

struct Storage::Impl {
    sqlite3* db = nullptr;
    std::mutex mutex;
    std::filesystem::path dbPath;
    
    ~Impl() { close(); }
    
    bool open(std::filesystem::path const& path) {
        std::lock_guard lock(mutex);
        dbPath = path;
        std::filesystem::create_directories(dbPath.parent_path());
        
        int rc = sqlite3_open_v2(dbPath.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
        if (rc != SQLITE_OK) return false;
        
        // Enable WAL mode for better concurrency
        sqlite3_exec(db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);
        sqlite3_exec(db, "PRAGMA foreign_keys=ON;", nullptr, nullptr, nullptr);
        
        // Create tables
        const char* schema = R"(
            CREATE TABLE IF NOT EXISTS notes (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                x REAL NOT NULL,
                y REAL NOT NULL,
                z REAL NOT NULL,
                text TEXT NOT NULL,
                fill_color INTEGER NOT NULL,
                border_color INTEGER NOT NULL,
                text_color INTEGER NOT NULL,
                scale REAL NOT NULL,
                yaw REAL NOT NULL,
                pitch REAL NOT NULL,
                opacity REAL NOT NULL,
                pinned INTEGER NOT NULL,
                starred INTEGER NOT NULL,
                shadow INTEGER NOT NULL,
                texture INTEGER NOT NULL,
                created_at INTEGER NOT NULL
            );
            
            CREATE TABLE IF NOT EXISTS config (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );
            
            CREATE TABLE IF NOT EXISTS lyrics_cache (
                song_hash TEXT PRIMARY KEY,
                title TEXT NOT NULL,
                artist TEXT NOT NULL,
                lyrics_json TEXT NOT NULL,
                fetched_at INTEGER NOT NULL
            );
        )";
        
        char* errMsg = nullptr;
        rc = sqlite3_exec(db, schema, nullptr, nullptr, &errMsg);
        if (rc != SQLITE_OK) {
            if (errMsg) sqlite3_free(errMsg);
            return false;
        }
        return true;
    }
    
    void close() {
        std::lock_guard lock(mutex);
        if (db) {
            sqlite3_close(db);
            db = nullptr;
        }
    }
    
    bool saveNote(Note const& note) {
        std::lock_guard lock(mutex);
        if (!db) return false;
        
        sqlite3_stmt* stmt;
        const char* sql = "INSERT OR REPLACE INTO notes (id, x, y, z, text, fill_color, border_color, text_color, scale, yaw, pitch, opacity, pinned, starred, shadow, texture, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return false;
        
        sqlite3_bind_int64(stmt, 1, note.id);
        sqlite3_bind_double(stmt, 2, note.pos.x);
        sqlite3_bind_double(stmt, 3, note.pos.y);
        sqlite3_bind_double(stmt, 4, note.pos.z);
        sqlite3_bind_text(stmt, 5, note.text.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 6, note.fillColor);
        sqlite3_bind_int64(stmt, 7, note.borderColor);
        sqlite3_bind_int64(stmt, 8, note.textColor);
        sqlite3_bind_double(stmt, 9, note.scale);
        sqlite3_bind_double(stmt, 10, note.yaw);
        sqlite3_bind_double(stmt, 11, note.pitch);
        sqlite3_bind_double(stmt, 12, note.opacity);
        sqlite3_bind_int(stmt, 13, note.pinned);
        sqlite3_bind_int(stmt, 14, note.starred);
        sqlite3_bind_int(stmt, 15, note.shadow);
        sqlite3_bind_int(stmt, 16, note.texture);
        sqlite3_bind_int64(stmt, 17, std::chrono::duration_cast<std::chrono::milliseconds>(note.created.time_since_epoch()).count());
        
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE;
    }
    
    std::vector<Note> loadAllNotes() {
        std::lock_guard lock(mutex);
        std::vector<Note> notes;
        if (!db) return notes;
        
        sqlite3_stmt* stmt;
        const char* sql = "SELECT id, x, y, z, text, fill_color, border_color, text_color, scale, yaw, pitch, opacity, pinned, starred, shadow, texture, created_at FROM notes";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return notes;
        
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Note note;
            note.id = sqlite3_column_int64(stmt, 0);
            note.pos.x = sqlite3_column_double(stmt, 1);
            note.pos.y = sqlite3_column_double(stmt, 2);
            note.pos.z = sqlite3_column_double(stmt, 3);
            note.text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
            note.fillColor = sqlite3_column_int64(stmt, 5);
            note.borderColor = sqlite3_column_int64(stmt, 6);
            note.textColor = sqlite3_column_int64(stmt, 7);
            note.scale = sqlite3_column_double(stmt, 8);
            note.yaw = sqlite3_column_double(stmt, 9);
            note.pitch = sqlite3_column_double(stmt, 10);
            note.opacity = sqlite3_column_double(stmt, 11);
            note.pinned = sqlite3_column_int(stmt, 12);
            note.starred = sqlite3_column_int(stmt, 13);
            note.shadow = sqlite3_column_int(stmt, 14);
            note.texture = sqlite3_column_int(stmt, 15);
            auto ms = sqlite3_column_int64(stmt, 16);
            note.created = std::chrono::steady_clock::time_point(std::chrono::milliseconds(ms));
            notes.push_back(note);
        }
        sqlite3_finalize(stmt);
        return notes;
    }
    
    bool deleteNote(uint64_t id) {
        std::lock_guard lock(mutex);
        if (!db) return false;
        
        sqlite3_stmt* stmt;
        const char* sql = "DELETE FROM notes WHERE id = ?";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return false;
        
        sqlite3_bind_int64(stmt, 1, id);
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE;
    }
    
    bool setConfig(std::string const& key, std::string const& value) {
        std::lock_guard lock(mutex);
        if (!db) return false;
        
        sqlite3_stmt* stmt;
        const char* sql = "INSERT OR REPLACE INTO config (key, value) VALUES (?, ?)";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return false;
        
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, value.c_str(), -1, SQLITE_TRANSIENT);
        
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE;
    }
    
    std::optional<std::string> getConfig(std::string const& key) {
        std::lock_guard lock(mutex);
        if (!db) return {};
        
        sqlite3_stmt* stmt;
        const char* sql = "SELECT value FROM config WHERE key = ?";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return {};
        
        sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_TRANSIENT);
        
        std::optional<std::string> result;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            result = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        }
        sqlite3_finalize(stmt);
        return result;
    }
    
    bool cacheLyrics(std::string const& songHash, SongInfo const& song) {
        std::lock_guard lock(mutex);
        if (!db) return false;
        
        // Serialize song to JSON (simplified)
        std::ostringstream json;
        json << "{\"title\":\"" << song.title << "\",\"artist\":\"" << song.artist << "\",\"duration\":" << song.duration << ",\"lines\":[";
        for (size_t i = 0; i < song.lines.size(); i++) {
            if (i) json << ",";
            json << "{\"text\":\"" << song.lines[i].text << "\",\"start\":" << song.lines[i].startTime << ",\"end\":" << song.lines[i].endTime << "}";
        }
        json << "]}";
        
        sqlite3_stmt* stmt;
        const char* sql = "INSERT OR REPLACE INTO lyrics_cache (song_hash, title, artist, lyrics_json, fetched_at) VALUES (?, ?, ?, ?, ?)";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return false;
        
        sqlite3_bind_text(stmt, 1, songHash.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, song.title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, song.artist.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, json.str().c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 5, std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        return rc == SQLITE_DONE;
    }
    
    std::optional<SongInfo> getCachedLyrics(std::string const& songHash) {
        std::lock_guard lock(mutex);
        if (!db) return {};
        
        sqlite3_stmt* stmt;
        const char* sql = "SELECT title, artist, lyrics_json FROM lyrics_cache WHERE song_hash = ?";
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK) return {};
        
        sqlite3_bind_text(stmt, 1, songHash.c_str(), -1, SQLITE_TRANSIENT);
        
        std::optional<SongInfo> result;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            SongInfo song;
            song.title = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            song.artist = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            // Parse JSON - simplified
            result = song;
        }
        sqlite3_finalize(stmt);
        return result;
    }
};

Storage::Storage() : pimpl(std::make_unique<Impl>()) {}
Storage::~Storage() = default;

bool Storage::open(std::filesystem::path const& path) { return pimpl->open(path); }
void Storage::close() { pimpl->close(); }
bool Storage::saveNote(Note const& note) { return pimpl->saveNote(note); }
std::vector<Note> Storage::loadAllNotes() { return pimpl->loadAllNotes(); }
bool Storage::deleteNote(uint64_t id) { return pimpl->deleteNote(id); }
bool Storage::setConfig(std::string const& key, std::string const& value) { return pimpl->setConfig(key, value); }
std::optional<std::string> Storage::getConfig(std::string const& key) { return pimpl->getConfig(key); }
bool Storage::cacheLyrics(std::string const& songHash, SongInfo const& song) { return pimpl->cacheLyrics(songHash, song); }
std::optional<SongInfo> Storage::getCachedLyrics(std::string const& songHash) { return pimpl->getCachedLyrics(songHash); }

} // namespace sl