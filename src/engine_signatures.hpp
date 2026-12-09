#pragma once
#include <cstdint>
#include <string_view>

namespace sl::engine {

struct Signature {
    const char* name;
    uintptr_t rva;
    std::string_view pattern;
};

// ============================================================================
// GENERATED SIGNATURES FOR MINECRAFT 1.26.70 (BUILD ID: c49cfa3e05869104c8915406b8865945b9d9c8a7)
// RUN: python3 tools/generate_signatures_1_26_70.py /path/to/libminecraftpe.so
// ============================================================================

inline constexpr Signature signatures[] = {
    // Storage hooks (for world identity tracking)
    {"storageLoad", 0x0, ""},
    {"storageSave", 0x0, ""},
    {"storageDtor", 0x0, ""},

    // ClientInstance getters
    {"localPlayer", 0x0, ""},
    {"clientRegion", 0x0, ""},
    {"cameraActor", 0x0, ""},
    {"fontHandle", 0x0, ""},
    {"latestHit", 0x0, ""},

    // Actor/Player
    {"actorStateVector", 0x0, ""},
    {"actorRotation", 0x0, ""},

    // Rendering pipeline
    {"renderLevel", 0x0, ""},           // GameRenderer::render / RenderLevel
    {"screenViewRender", 0x0, ""},      // ScreenView::render

    // Font/Text
    {"drawCached", 0x0, ""},            // Font::drawCached
    {"fontWidth", 0x0, ""},             // Font::getWidth
    {"fontHandleDtor", 0x0, ""},

    // Tessellator
    {"tessBegin", 0x0, ""},
    {"tessVertex", 0x0, ""},
    {"renderMesh", 0x0, ""},

    // Materials/Shaders
    {"materialCtor", 0x0, ""},
    {"shaderColorSet", 0x0, ""},

    // Blocks
    {"solidBlock", 0x0, ""},

    // Matrix stack
    {"matrixPush", 0x0, ""},
    {"matrixPop", 0x0, ""},

    // UI
    {"uiFill", 0x0, ""},
    {"uiDrawText", 0x0, ""},
    {"uiFlushText", 0x0, ""},
    {"uiFullClip", 0x0, ""},

    // Touch input
    {"touchNative", 0x0, ""},
};

}