#pragma once
#include "notes.hpp"
#include <functional>
#include <optional>
#include <chrono>
#include <mutex>

namespace sl {

enum class AimAction { None, Delete, Pin, Star };

struct EditorSession {
    uint64_t targetNote = 0;
    Vec placement;
    std::pair<double, double> facing;  // yaw, pitch
    bool opened = false;
};

struct EditorCanvas;  // Forward

class Editor {
public:
    bool visible = false;
    uint64_t capture = 0;
    
    void layout(float w, float h, float rw, float rh);
    void draw(EditorCanvas& canvas);
    bool touch(int action, float x, float y, class Controller& controller, Vec placement, std::pair<double, double> facing);
    void open(Controller& controller, uint64_t target);
    void close();
};

struct Note {
    uint64_t id = 0;
    Vec pos = {0, 80, 0};
    std::string text = "Hello world!";
    uint32_t fillColor = 0xFF202020;
    uint32_t borderColor = 0xFFFFFFFF;
    uint32_t textColor = 0xFFFFFFFF;
    double scale = 1.0;
    double yaw = 0, pitch = 0;
    float opacity = 1.0f;
    bool pinned = false;
    bool starred = false;
    bool shadow = true;
    int texture = 0;  // 0=flat, 1=panel, 2=frame, 3=custom, 4=grid, 5-9=patterns
    std::chrono::steady_clock::time_point created;
};

class Controller {
public:
    Controller();
    ~Controller();
    
    void enabled(bool v) { enabled_ = v; }
    bool isEnabled() const { return enabled_; }
    bool isOpen() const { return db_ != nullptr; }
    
    void open(std::filesystem::path const& root);
    void close();
    
    void playerAnchor(std::optional<Vec> anchor, double dt);
    void release();
    
    void clearAim();
    void updateAim(Camera const& cam, Vec const& forward, class Renderer& renderer, double reach);
    
    uint64_t aimed() const { return aimedNote_; }
    bool press(Camera const& cam, Vec const& forward, Renderer& renderer, double reach);
    void move(Camera const& cam, Vec const& forward);
    
    void togglePin(bool value);
    void toggleStar(bool value);
    void removeAimed();
    
    void render(Camera const& cam, Renderer& renderer);
    
    void text(std::string const& t);
    
    // Lyrics-specific
    void setCurrentSong(SongInfo const& song);
    void setSongProgress(double progress);
    
private:
    bool enabled_ = true;
    void* db_ = nullptr;  // SQLite database
    std::optional<Vec> playerAnchor_;
    std::chrono::steady_clock::time_point lastAnchorUpdate_;
    
    uint64_t aimedNote_ = 0;
    uint64_t grabbedNote_ = 0;
    Vec grabOffset_;
    bool aimValid_ = false;
    
    // Lyrics state
    SongInfo currentSong_;
    double songProgress_ = 0;
    std::chrono::steady_clock::time_point songStart_;
};

inline constexpr double Style::distance = 20.0;

// Forward declare for native.cpp
extern SkyLyricsConfig config;
extern Editor editor;
extern EditorSession editorSession;
extern uint64_t editorEpoch;
extern AimAction pendingAction;
extern std::chrono::steady_clock::time_point pendingAt;
extern std::chrono::steady_clock::time_point lastEditorFrame;
extern std::chrono::steady_clock::time_point lastFrame;
extern std::chrono::steady_clock::time_point lastAimFrame;
extern std::chrono::steady_clock::time_point lastMove;
extern bool grab, dragging;
extern SongInfo currentSong;
extern std::atomic<bool> songChanged;
extern std::chrono::steady_clock::time_point songStartTime;
extern double currentSongProgress;

void invalidateWorld();
bool worldReady();
bool syncWorld();
void captureEditorSession();
void aimedAction(AimAction action);

} // namespace sl