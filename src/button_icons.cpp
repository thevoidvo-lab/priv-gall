#include "button_icons.hpp"
#include <vector>

namespace sl {

// Minimal 32x32 transparent PNG (1x1 pixel) - placeholder
// Replace with actual icon PNGs at build time using tools/embed_editor.py equivalent

// 1x1 transparent PNG (67 bytes)
static const unsigned char transparent_png[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A,  // PNG signature
    0x00, 0x00, 0x00, 0x0D,  // IHDR chunk length
    0x49, 0x48, 0x44, 0x52,  // "IHDR"
    0x00, 0x00, 0x00, 0x20,  // width: 32
    0x00, 0x00, 0x00, 0x20,  // height: 32
    0x08, 0x06, 0x00, 0x00, 0x00,  // bit depth 8, color type 6 (RGBA), compression 0, filter 0, interlace 0
    0x73, 0x7A, 0x7A, 0xF4,  // CRC
    0x00, 0x00, 0x00, 0x0C,  // IDAT chunk length
    0x49, 0x44, 0x41, 0x54,  // "IDAT"
    0x78, 0x9C, 0x63, 0x00, 0x01, 0x00, 0x00, 0x05, 0x00, 0x01,  // compressed data (minimal)
    0x0D, 0x0A, 0x2D, 0xB4,  // CRC
    0x00, 0x00, 0x00, 0x00,  // IEND chunk length
    0x49, 0x45, 0x4E, 0x44,  // "IEND"
    0xAE, 0x42, 0x60, 0x82   // CRC
};

// Icon data (all placeholders - replace with actual icons)
const unsigned char icon_menu_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_menu_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_playpause_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_playpause_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_next_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_next_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_prev_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_prev_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_lock_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_lock_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_library_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_library_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_settings_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };
const unsigned char icon_settings_active_png[] = { transparent_png, transparent_png + sizeof(transparent_png) };

const size_t icon_menu_png_size = sizeof(transparent_png);
const size_t icon_menu_active_png_size = sizeof(transparent_png);
const size_t icon_playpause_png_size = sizeof(transparent_png);
const size_t icon_playpause_active_png_size = sizeof(transparent_png);
const size_t icon_next_png_size = sizeof(transparent_png);
const size_t icon_next_active_png_size = sizeof(transparent_png);
const size_t icon_prev_png_size = sizeof(transparent_png);
const size_t icon_prev_active_png_size = sizeof(transparent_png);
const size_t icon_lock_png_size = sizeof(transparent_png);
const size_t icon_lock_active_png_size = sizeof(transparent_png);
const size_t icon_library_png_size = sizeof(transparent_png);
const size_t icon_library_active_png_size = sizeof(transparent_png);
const size_t icon_settings_png_size = sizeof(transparent_png);
const size_t icon_settings_active_png_size = sizeof(transparent_png);

std::vector<unsigned char> buttonIcon(int index, bool active) {
    const unsigned char* data = nullptr;
    size_t size = 0;
    
    switch (index) {
        case ICON_MENU:
            data = active ? icon_menu_active_png : icon_menu_png;
            size = active ? icon_menu_active_png_size : icon_menu_png_size;
            break;
        case ICON_PLAYPAUSE:
            data = active ? icon_playpause_active_png : icon_playpause_png;
            size = active ? icon_playpause_active_png_size : icon_playpause_png_size;
            break;
        case ICON_NEXT:
            data = active ? icon_next_active_png : icon_next_png;
            size = active ? icon_next_active_png_size : icon_next_png_size;
            break;
        case ICON_PREV:
            data = active ? icon_prev_active_png : icon_prev_png;
            size = active ? icon_prev_active_png_size : icon_prev_png_size;
            break;
        case ICON_LOCK:
            data = active ? icon_lock_active_png : icon_lock_png;
            size = active ? icon_lock_active_png_size : icon_lock_png_size;
            break;
        case ICON_LIBRARY:
            data = active ? icon_library_active_png : icon_library_png;
            size = active ? icon_library_active_png_size : icon_library_png_size;
            break;
        case ICON_SETTINGS:
            data = active ? icon_settings_active_png : icon_settings_png;
            size = active ? icon_settings_active_png_size : icon_settings_png_size;
            break;
        default:
            data = transparent_png;
            size = sizeof(transparent_png);
    }
    
    return std::vector<unsigned char>(data, data + size);
}

} // namespace sl