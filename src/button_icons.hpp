#pragma once
#include <vector>
#include <span>

namespace sl {

// Button icon indices matching ModMenu registration order
enum ButtonIcon {
    ICON_MENU = 0,        // Toggle lyrics (main)
    ICON_PLAYPAUSE = 1,   // Play/Pause
    ICON_NEXT = 2,        // Next song
    ICON_PREV = 3,        // Previous song
    ICON_LOCK = 4,        // Lock view
    ICON_LIBRARY = 5,     // Song library
    ICON_SETTINGS = 6,    // Settings
    ICON_COUNT = 7
};

// Get icon data for button (inactive state)
std::vector<unsigned char> buttonIcon(int index, bool active = false);

// Get icon dimensions
constexpr int ICON_WIDTH = 32;
constexpr int ICON_HEIGHT = 32;

// Embedded PNG data for each icon (base64 decoded at build time)
// These are placeholder - replace with actual PNG bytes
extern const unsigned char icon_menu_png[];
extern const unsigned char icon_menu_active_png[];
extern const unsigned char icon_playpause_png[];
extern const unsigned char icon_playpause_active_png[];
extern const unsigned char icon_next_png[];
extern const unsigned char icon_next_active_png[];
extern const unsigned char icon_prev_png[];
extern const unsigned char icon_prev_active_png[];
extern const unsigned char icon_lock_png[];
extern const unsigned char icon_lock_active_png[];
extern const unsigned char icon_library_png[];
extern const unsigned char icon_library_active_png[];
extern const unsigned char icon_settings_png[];
extern const unsigned char icon_settings_active_png[];
extern const size_t icon_menu_png_size;
extern const size_t icon_menu_active_png_size;
extern const size_t icon_playpause_png_size;
extern const size_t icon_playpause_active_png_size;
extern const size_t icon_next_png_size;
extern const size_t icon_next_active_png_size;
extern const size_t icon_prev_png_size;
extern const size_t icon_prev_active_png_size;
extern const size_t icon_lock_png_size;
extern const size_t icon_lock_active_png_size;
extern const size_t icon_library_png_size;
extern const size_t icon_library_active_png_size;
extern const size_t icon_settings_png_size;
extern const size_t icon_settings_active_png_size;

} // namespace sl