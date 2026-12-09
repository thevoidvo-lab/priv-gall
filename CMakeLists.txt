cmake_minimum_required(VERSION 3.20)
project(SkyLyrics VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(ANDROID)
    set(PRELOADER_LIBRARY "" CACHE FILEPATH "Path to libpreloader.so")
    if(NOT EXISTS "${PRELOADER_LIBRARY}")
        message(FATAL_ERROR "Set PRELOADER_LIBRARY to the matching launcher library")
    endif()

    add_library(skylyrics SHARED
        src/native.cpp
        src/lyrics_renderer.cpp
        src/sky_renderer.cpp
        src/camera.cpp
        src/world_scope.cpp
        src/storage.cpp
        src/controller.cpp
        src/text_layout.cpp
        src/occlusion.cpp
        src/panel.cpp
        src/font_atlas.cpp
        src/button_icons.cpp
    )

    target_include_directories(skylyrics PRIVATE src sdk)
    target_compile_options(skylyrics PRIVATE
        -Wall -Wextra -Wpedantic
        -fvisibility=hidden -fvisibility-inlines-hidden
        -DANDROID -D__ANDROID__
    )
    target_link_libraries(skylyrics PRIVATE
        "${PRELOADER_LIBRARY}"
        log dl
        android
        EGL
        GLESv3
    )
    target_link_options(skylyrics PRIVATE
        -Wl,--no-undefined
        -Wl,-z,nodelete
        -Wl,-soname,libskylyrics.so
    )
else()
    enable_testing()
    add_library(skylyrics_core STATIC
        src/lyrics_renderer.cpp
        src/sky_renderer.cpp
        src/camera.cpp
        src/world_scope.cpp
        src/storage.cpp
        src/controller.cpp
        src/text_layout.cpp
        src/occlusion.cpp
        src/panel.cpp
        src/font_atlas.cpp
    )
    target_include_directories(skylyrics_core PUBLIC src)
    foreach(t core controller storage panel occlusion camera text_layout sky_renderer lyrics_renderer font_atlas)
        add_executable(${t}_test tests/${t}.cpp)
        target_link_libraries(${t}_test PRIVATE skylyrics_core)
        target_compile_options(${t}_test PRIVATE -UNDEBUG)
        add_test(NAME ${t} COMMAND ${t}_test)
    endforeach()
endif()